#include "task.h"
#include "parallel.h"
#include "worker.h"
#include "frame_packet.h"
#include "avi.h"
#include "gfx.h"
extern const u8 _binary_ok_pva_start[],_binary_ok_pva_end[];
extern const u8 _binary_fault_pva_start[],_binary_fault_pva_end[];
void __real_ui_init(void);
static Task tasks[2];
/* Inspect page permissions without touching absent or disallowed data. */
static u64 flags_at(u64 *table,u64 a){
    u64 rights=7;
    for(int shift=39;shift>=12;shift-=9){
        u64 entry=table[(a>>shift)&511];
        if(!(entry&1))return 0;
        if(entry>>63)rights|=8;
        if(!(entry&2))rights&=~2ull;
        if(!(entry&4))rights&=~4ull;
        if(shift==12||(entry&128))break;
        table=(u64*)(entry&0x000ffffffffff000ull);
    }
    return rights;
}
static void audit(void){
    u64 *k=kernel_map(),base=boot->arena;
    u64 nx=user_nx()?8:0;
    if(flags_at(k,0)||flags_at(k,base+MAX_KERNEL)||flags_at(k,PVA_BASE)||
       flags_at(k,base)!=1||flags_at(k,(u64)&tasks)!=(3|nx)||
       flags_at(k,(u64)payload)!=(1|nx)||flags_at(k,(u64)boot)!=(1|nx)||
       flags_at(k,(u64)k)!=(3|nx)||flags_at(k,boot->framebuffer)!=(3|nx))
        panic("Kernel mapping permissions");
    if(tasks[0].space==tasks[1].space||tasks[0].top==tasks[1].top)panic("Task overlap");
    for(int i=0;i<2;i++){
        u64 *t=tasks[i].top;
        if(flags_at(t,PVA_BASE)!=5||flags_at(t,PVA_BASE+PVA_DATA)!=(7|nx)||
           flags_at(t,PVA_BASE+PVA_INPUT)!=(5|nx)||flags_at(t,PVA_BASE+PVA_OUTPUT)!=(7|nx)||
           flags_at(t,PVA_BASE+PVA_STORE-4096)||flags_at(t,PVA_BASE+PVA_STORE)!=(7|nx)||
           flags_at(t,PVA_BASE+PVA_STORE+PVA_STORE_SIZE)||
           flags_at(t,PVA_BASE+PVA_STACK-4096)||flags_at(t,PVA_BASE+PVA_END)||
           flags_at(t,PVA_BASE+PVA_STACK)!=(7|nx)||flags_at(t,base)!=1||
           flags_at(t,(u64)tasks[i].space)!=(3|nx))panic("Task mapping permissions");
    }
    logf_("PAGE-TEST PASS: read-only text, protected media, supervisor mappings and stack guards\n");
}
static void check_worker(void){
    size_t bytes;
    const void *pkg=application_package(A_FRAME,&bytes);
    Task *t=&tasks[0];
    if(!pkg||!task_worker_start(t,pkg,bytes))panic("Frame worker start");
    const u32 capacity=2*1024*1024+17;
    if(task_worker_memory(t,0)||task_worker_memory(t,WORKER_LIMIT+1u))panic("Worker limit");
    u8 *memory=task_worker_memory(t,capacity);
    u64 flags=user_nx()?15:7;
    if(!memory||task_worker_memory(t,4096)||flags_at(t->top,WORKER_BASE)!=flags||
       flags_at(t->top,WORKER_BASE+capacity-1)!=flags||
       flags_at(t->top,WORKER_BASE+align_up(capacity,4096))||
       flags_at(t->top,PVA_BASE+PVA_STORE)||flags_at(kernel_map(),WORKER_BASE)||
       flags_at(t->top,(u64)memory)!=(3|(user_nx()?8:0)))panic("Worker memory boundary");
    FrameJob *job=(FrameJob*)(t->space+PVA_INPUT);
    *job=(FrameJob){.codec=AVI_BGR24,.width=2,.height=2,.stride=8,.length=16,
        .image=2*1024*1024,.scratch=capacity,.capacity=capacity};
    u8 rgb[]={255,0,0,255,255,255,0,0,0,0,255,0,255,0,0,0};
    u32 expected[]={0xff0000,0xff00,0xff,0xffffff};
    memcpy(memory,rgb,16);
    if(!task_worker_step(t)||*(u32*)(t->space+PVA_OUTPUT)!=1||
       memcmp(expected,memory+job->image,sizeof expected))panic("Frame pixels");
    job->codec=AVI_MJPEG;
    if(!task_worker_step(t)||*(u32*)(t->space+PVA_OUTPUT))panic("Bad JPEG");
    task_stop(t);
    logf_("FRAME-TEST PASS: CPL3, guarded 2 MiB boundary, BGR flip, malformed JPEG rejected\n");
}

static void progress(void *arg,int start,int end){
    u32 *data=arg;
    for(int i=start;i<end;i++){
        u32 n=data[i]+i+1;
        for(int pass=0;pass<40;pass++)n=(n<<7)^(n>>25)^0x67181d25u;
        data[i]=n;
    }
}
static void check_smp(void){
    u32 actual[2500]={0},expected[2500]={0};
    u64 before=parallel_count();
    for(int run=0;run<144;run++){
        int start=run%21,end=2500-((run*199)%2499);
        parallel_rows(actual,start,end,run%47+1,progress);
        progress(expected,start,end);
        if(memcmp(actual,expected,sizeof actual))panic("Parallel ranges");
    }
    u64 used=parallel_count()-before;
    if(processors_online()>1&&!used)panic("No secondary completed work");
    logf_("SMP-TEST PASS: online=%d secondary jobs=%lu\n",processors_online(),used);
}
void __wrap_ui_init(void){
    check_smp();
    u64 before=heap_used;
    size_t free_run=page_largest();
    if(free_run<8192)panic("Reclaimable RAM");
    void *filled=page_acquire(free_run-4096);
    if(!filled||task_start(&tasks[0],_binary_ok_pva_start,_binary_ok_pva_end-_binary_ok_pva_start)||
       tasks[0].active||!tasks[0].error||!page_release(filled)||heap_used!=before)
        panic("OOM handling");
    logf_("OOM-TEST PASS: rejected process, heap available again\n");
    if(!task_start(&tasks[0],_binary_ok_pva_start,_binary_ok_pva_end-_binary_ok_pva_start)
        ||!task_start(&tasks[1],_binary_fault_pva_start,_binary_fault_pva_end-_binary_fault_pva_start))
        panic("CPU test packages");
    audit();
    u64 deadline=millis()+4500;
    while(tasks[0].active||tasks[1].active){
        for(int i=0;i<2;i++)task_run(&tasks[i]);
        if(millis()>deadline)panic("CPU test timeout");
        cpu_idle();
    }
    if(!tasks[0].closed||tasks[0].error||!tasks[1].error||tasks[1].regs.vector!=6||
       tasks[0].frames!=1||tasks[1].frames!=1||!tasks[0].preemptions||!tasks[1].preemptions)
        panic("CPU test state");
    logf_("CPU-TEST PASS: two user processes, IRQ preemption, exit, fault isolation\n");
    if(appdata_count()!=2||tasks[0].space[PVA_STORE]!=42||tasks[1].space[PVA_STORE]!=97||
       !appdata_delete(tasks[0].identity)||appdata_read(tasks[0].identity,NULL)||
       appdata_read(tasks[1].identity,NULL)!=PVA_STORE_SIZE||!appdata_delete(tasks[1].identity))
        panic("Private application records");
    logf_("STORE-TEST PASS: two isolated 64 KiB records, guarded copies and rate limit\n");
    task_stop(&tasks[0]);task_stop(&tasks[1]);
    check_worker();
    if(heap_used!=before)panic("CPU page reclamation");
    logf_("MEMORY-TEST PASS: process pages released\n");
    __real_ui_init();
}
