/* Single-core user scheduler. Each task gets a private PML4, one 2 MiB
 * virtual range and a private FX state. An IRQ returns to the main loop
 * even when the application never calls a service. */
#include "task.h"
#include "firmware.h"
#include "io.h"
#include "codec.h"
#include "worker.h"

static bool stop_error(Task *t,const char *s){
    t->error=s;t->active=false;
    logf_("Task stopped: %s\n",s);return false;
}
static bool allocate_task(Task *t){
    t->top=page_acquire(4*4096+PVA_END+(t->worker?0:sizeof(PvaSurface)));
    if(!t->top)return false;
    t->space=(u8*)t->top+4*4096;
    t->surface=t->worker?NULL:(PvaSurface*)(t->space+PVA_END);
    u64 *pdpt=t->top+512,*pd=pdpt+512,*pt=pd+512;
    memcpy(t->top,kernel_map(),4096);
    t->top[PVA_BASE>>39]=(u64)pdpt|7;
    pdpt[0]=(u64)pd|7;pd[0]=(u64)pt|7;
    for(int i=0;i<PVA_END;i+=4096){
        if(i>=PVA_OUTPUT+(int)sizeof(PvaSurface)&&i<PVA_STACK&&
           (t->worker||i<PVA_STORE||i>=PVA_STORE+(int)PVA_STORE_SIZE))continue;
        u64 flags=5;
        if(i>=PVA_DATA){
            if(i!=PVA_INPUT)flags|=2;
            if(user_nx())flags|=1ull<<63;
        }
        pt[i/4096]=(u64)(t->space+i)|flags;
    }
    return true;
}
void task_stop(Task *t){
    if(t->active||t->closed||t->error)
        logf_("Task released: frames=%lu preemptions=%u\n",t->frames,t->preemptions);
    if(t->extended&&!page_release(t->extended))panic("Gorev sayfalari");
    t->extended=NULL;
    if(t->top&&!page_release(t->top))panic("Uygulama bellegi");
    t->top=NULL;t->space=NULL;t->surface=NULL;t->frames=0;
    t->active=t->closed=t->waiting=t->worker=false;
    t->error=NULL;
    t->input=(PvaInput){0};
    t->save_after=0;
    memset(t->identity,0,sizeof t->identity);
    memset(t->package_name,0,sizeof t->package_name);
}
static bool start(Task *t,const void *binary,size_t n,bool worker){
    task_stop(t);t->worker=worker;
    if(!use_irq_timer)return stop_error(t,"İşlem zamanlayıcısı kullanılamıyor.");
    PvaHeader h;
    if(!pva_header(binary,n,&h))
        return stop_error(t,"Uygulama bu sürümle uyumlu değil.");
    if(kernel_map()[PVA_BASE>>39])return stop_error(t,"Adres aralığı kullanımda.");
    if(!allocate_task(t))return stop_error(t,"Program için yeterli boş bellek yok.");
    memcpy(t->space,binary,n);
    t->regs=(Registers){.cs=0x23,.ss=0x1b,.flags=0x202,.rip=PVA_BASE+h.start,.rsp=PVA_BASE+PVA_END-8};
    /* A C entry point expects RSP % 16 == 8. FPU starts with masked exceptions. */
    t->regs.fx[0]=0x7f;t->regs.fx[1]=3;
    t->regs.fx[24]=0x80;t->regs.fx[25]=0x1f;
    t->active=t->waiting=true;
    t->frames=t->spent=t->preemptions=t->deadline=t->watchdog=0;
    logf_("Task ready: PVA1 size=%lu NX=%d\n",n,user_nx());
    return true;
}
bool task_start_named(Task *t,const void *binary,size_t n,const char *name){
    if(!start(t,binary,n,false))return false;
    /* Use the private copy already handed to this task, not its pathname,
     * mutable source file or a digest embedded by the package author. */
    appdata_hash(t->space,n,t->identity);
    COPY(t->package_name,name&&valid_name(name)?name:"PVA");
    t->input.saved_bytes=appdata_read(t->identity,t->space+PVA_STORE);
    t->input.store_capacity=PVA_STORE_SIZE;
    if(t->input.saved_bytes)logf_("PVA: loaded record bytes=%u\n",t->input.saved_bytes);
    return true;
}
bool task_start(Task *t,const void *binary,size_t n){return task_start_named(t,binary,n,"PVA");}
bool task_worker_start(Task *t,const void *binary,size_t n){return start(t,binary,n,true);}
/* Extend an internal worker only before its first time slice. The
 * supervisor owns all mapping pages. No caller-provided virtual or
 * physical addresses, device memory, or writable-executable aliases. */
void *task_worker_memory(Task *t,size_t n){
    if(!t->worker||!t->active||t->extended||t->frames||t->spent||!n||n>WORKER_LIMIT)return NULL;
    n=align_up(n,4096);
    u32 tables=(n+0x1fffff)>>21;
    u64 *pd=t->top+1024;
    for(u32 i=0;i<tables;i++)if(pd[1+i])return NULL;
    u64 *pt=page_acquire(n+tables*4096);
    if(!pt)return NULL;
    t->extended=pt;
    u8 *base=(u8*)pt+tables*4096;
    u64 flags=user_nx()?7|(1ul<<63):7;
    for(u32 i=0;i<n/4096;i++)pt[i]=(u64)(base+i*4096)|flags;
    for(u32 i=0;i<tables;i++)pd[1+i]=(u64)(pt+i*512)|7;
    return base;
}
static bool run_slice(Task *t){
    Registers *r=&t->regs;
    u64 start=tsc();
    enter_user(r,(u64)t->top);
    t->spent+=tsc()-start;
    bool irq=(r->vector>=32&&r->vector<48)||r->vector==LAPIC_TIMER_VECTOR||
             r->vector==LAPIC_SPURIOUS_VECTOR;
    if(irq){interrupt_entry(&r->vector);t->preemptions++;}
    if(r->cs!=0x23||r->ss!=0x1b||r->rip<PVA_BASE||r->rip>=PVA_BASE+PVA_DATA||
        r->rsp<PVA_BASE+PVA_STACK||r->rsp>=PVA_BASE+PVA_END)
        return stop_error(t,"Uygulama kendi bellek alanının dışına çıktı.");
    if(r->vector==0x81){
        u64 service=r->rax;
        r->rax=0;
        if(t->worker){
            if(service!=CODEC_SERVICE)return stop_error(t,"Geçersiz işçi çağrısı.");
            t->frames++;t->waiting=true;
            return false;
        }
        if(service==PVA_SAVE){
            if(!r->rdi||r->rdi>PVA_STORE_SIZE)return true;
            if(millis()<t->save_after){r->rax=PVA_SAVE_BUSY;return true;}
            t->save_after=millis()+1000;
            u32 n=(u32)r->rdi;
            if(appdata_write(t->identity,t->package_name,t->space+PVA_STORE,n)){
                t->input.saved_bytes=n;
                r->rax=volume?PVA_SAVE_QUEUED:PVA_SAVE_MEMORY;
                logf_("PVA: saved record bytes=%u persistent=%d\n",n,volume!=NULL);
            }
            return true;
        }
        if(service==PVA_RESTORE){
            memset(t->space+PVA_STORE,0,PVA_STORE_SIZE);
            t->input.saved_bytes=appdata_read(t->identity,t->space+PVA_STORE);
            r->rax=t->input.saved_bytes;
            return true;
        }
        if(service==PVA_PRESENT){
            PvaSurface *source=(PvaSurface*)(t->space+PVA_OUTPUT);
            if(source->count>PVA_LABELS)return stop_error(t,"Çok fazla metin etiketi gönderildi.");
            /* The compositor reads the last completed frame, never an
             * interrupted operation in the application's drawing buffer. */
            memcpy(t->surface,source,sizeof(*source));
            for(u32 i=0;i<t->surface->count;i++){
                PvaLabel *l=t->surface->labels+i;
                l->text[sizeof(l->text)-1]=0;
                l->x=clamp(l->x,0,PVA_W);l->y=clamp(l->y,0,PVA_H);
                l->scale=clamp(l->scale,0,5);
            }
            if(!t->frames)logf_("Task first frame: CPL=%lu preemptions=%u\n",r->cs&3,t->preemptions);
            t->frames++;t->waiting=true;t->watchdog=0;
            t->deadline=millis()+clamp(r->rdi>1500?1500:(int)r->rdi,10,1500);
            return false;
        }
        if(service==PVA_EXIT){
            t->active=false;t->closed=true;
            logf_("Task exited normally\n");return false;
        }
        if(service==PVA_YIELD)return false;
        return stop_error(t,"Bilinmeyen sistem çağrısı.");
    }
    if(irq)return true;
    logf_("Task exception %lu CPL=%lu\n",r->vector,r->cs&3);
    return stop_error(t,"Uygulama bir işlemci hatası nedeniyle durduruldu.");
}
/* The kernel regains control on every timer IRQ. A service operation has
 * a separate bounded budget and cannot call the desktop presentation API. */
int task_worker_poll(Task *t,int interrupts){
    if(!t->worker||!t->active||interrupts<1||interrupts>64)return -1;
    if(t->waiting)t->watchdog=0;
    t->waiting=false;
    for(int i=0;i<interrupts;i++){
        if(++t->watchdog>1200){stop_error(t,"İşlem zaman aşımına uğradı.");return -1;}
        if(!run_slice(t))return t->active&&t->waiting?1:-1;
    }
    return 0;
}
bool task_worker_step(Task *t){
    int status=task_worker_poll(t,64);
    if(!status)return stop_error(t,"İşlem zaman aşımına uğradı.");
    return status>0;
}
bool task_run(Task *t){
    if(!t->active||t->worker)return false;
    if(t->waiting){
        if(millis()<t->deadline&&!t->input.key&&!t->input.scroll&&!t->input.pressed&&!t->input.released)return false;
        t->input.ms=millis();t->input.seed=random32();
        memcpy(t->space+PVA_INPUT,&t->input,sizeof(t->input));
        t->input.pressed=t->input.released=t->input.scroll=0;
        t->input.key=t->input.mods=t->input.character=0;
        t->waiting=false;
    }
    for(int i=0;i<3;i++){
        if(++t->watchdog>135){
            stop_error(t,"Uygulama yanıt vermiyor.");break;
        }
        if(!run_slice(t))break;
    }
    return t->waiting||!t->active;
}
