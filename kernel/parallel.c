/* APs never switch to a process CR3, touch the allocator, or perform I/O.
 * They wake for one disjoint, synchronous batch of work, then park in HLT.
 * Only the supervisor supplies function pointers. A delayed AP can lose
 * its reservation to the boot CPU, but cannot replay a completed batch. */
#include "parallel.h"
#include "firmware.h"
#include "platform.h"
#include "task.h"
#include "io.h"

enum { IDLE,READY,RUNNING,DONE };
typedef struct ALIGN(64) {
    u32 id,state;
    int start,end;
    RowTask work;
    void *ctx;
    u64 batches;
    bool awake;
} Processor;

static Processor cores[PROCESSOR_LIMIT];
static int online=1;
static volatile int starting;
void *volatile ap_stack_top;

extern const u8 ap_stub[],ap_stub_end[],ap_page_root[],ap_mode[],ap_far[],
                ap_gd[],ap_gdt[],ap_long[],ap_target[];
extern void ap_arrive(void);
static bool claim(Processor *p){
    u32 expected=READY;
    return __atomic_compare_exchange_n(&p->state,&expected,RUNNING,false,
                                        __ATOMIC_ACQUIRE,__ATOMIC_RELAXED);
}
NORETURN void worker_entry(void){
    int index=starting;
    Processor *p=cores+index;
    processor_descriptors(index);
    apic_worker_init();
    if(apic_read_id()!=p->id)for(;;)__asm__ volatile("cli; hlt");
    __atomic_store_n(&p->awake,true,__ATOMIC_RELEASE);
    for(;;){
        if(claim(p)){
            p->work(p->ctx,p->start,p->end);
            __atomic_fetch_add(&p->batches,1,__ATOMIC_RELAXED);
            __atomic_store_n(&p->state,DONE,__ATOMIC_RELEASE);
        }
        /* Interrupts stay masked from the state check until STI's one
         * instruction shadow. A racing IPI therefore cannot be lost. */
        __asm__ volatile("sti; hlt; cli":::"memory");
    }
}
static bool start(Processor *p,u64 page){
    ap_stack_top=processor_stack();
    starting=online;
    barrier();
    if(!apic_send(p->id,0xc500))return false; /* INIT assert */
    delay_us(10000);
    if(!apic_send(p->id,0x8500))return false;
    delay_us(200);
    for(int i=0;i<2;i++){
        if(!apic_send(p->id,0x4600|(u32)(page>>12)))return false;
        delay_us(250);
        if(__atomic_load_n(&p->awake,__ATOMIC_ACQUIRE))return true;
    }
    u64 deadline=millis()+400;
    while(millis()<deadline){
        if(__atomic_load_n(&p->awake,__ATOMIC_ACQUIRE))return true;
        relax();
    }
    return false;
}
void parallel_init(void){
    u64 page=boot->startup_page;
    if(!apic_running()||acpi.count<2||page<0x1000||page>0x9f000||(page&4095))return;
    u8 *image=(u8*)page;
    size_t n=(u64)ap_stub_end-(u64)ap_stub;
    if(!n||n>4096)return;
    cores[0].id=apic_read_id();
    memset(image,0,4096);
    memcpy(image,ap_stub,n);
#define OFFSET(symbol) ((u64)(symbol)-(u64)ap_stub)
#define PATCH(symbol,delta,value) do{u32 word=(u32)(value);memcpy(image+OFFSET(symbol)+(delta),&word,4);}while(0)
    PATCH(ap_gd,2,page+OFFSET(ap_gdt));
    PATCH(ap_far,0,page+OFFSET(ap_long));
    PATCH(ap_page_root,0,(u64)kernel_map());
    PATCH(ap_mode,0,0x100u|(user_nx()?0x800u:0u));
    u64 target=(u64)&ap_arrive;
    memcpy(image+OFFSET(ap_target),&target,sizeof target);
#undef PATCH
#undef OFFSET
    protect_startup_page(page,true);
    for(u32 i=0;i<acpi.count&&online<PROCESSOR_LIMIT;i++){
        if(acpi.id[i]==cores[0].id)continue;
        Processor *p=cores+online;
        p->id=acpi.id[i];
        if(!start(p,page)){
            /* A delayed AP must retain both its stack and its index. */
            logf_("SMP: CPU %u startup timeout\n",p->id);break;
        }
        online++;
    }
    logf_("SMP: online=%d firmware=%u BSP=%u\n",online,acpi.count,cores[0].id);
}
int processors_online(void){return online;}
int processors_present(void){return max(1,acpi.count);}
u64 parallel_count(void){
    u64 total=0;
    for(int i=1;i<online;i++)total+=__atomic_load_n(&cores[i].batches,__ATOMIC_RELAXED);
    return total;
}
void parallel_rows(void *ctx,int start,int end,int grain,RowTask work){
    if(end<=start)return;
    int count=end-start;
    int used=min(online,count/max(1,grain));
    if(used<2){work(ctx,start,end);return;}
    for(int i=1;i<used;i++){
        Processor *p=cores+i;
        p->work=work;p->ctx=ctx;
        p->start=start+(i64)count*i/used;
        p->end=start+(i64)count*(i+1)/used;
        __atomic_store_n(&p->state,READY,__ATOMIC_RELEASE);
        apic_send(p->id,0x4000|LAPIC_WORK_VECTOR);
    }
    work(ctx,start,start+count/used);
    for(int i=1;i<used;i++){
        Processor *p=cores+i;
        if(claim(p))work(ctx,p->start,p->end);
        else while(__atomic_load_n(&p->state,__ATOMIC_ACQUIRE)!=DONE)relax();
        __atomic_store_n(&p->state,IDLE,__ATOMIC_RELEASE);
    }
}
