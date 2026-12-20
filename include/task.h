#pragma once
#include "platform.h"
#include "appdata.h"
typedef struct {
    u64 r15,r14,r13,r12,r11,r10,r9,r8,rdi,rsi,rbp,rbx,rdx,rcx,rax;
    u64 vector,error,rip,cs,flags,rsp,ss;
    u8 fx[512] ALIGN(16);
} Registers;
_Static_assert(offsetof(Registers,fx)==176,"CPL3 interrupt frame");
typedef struct {
    Registers regs;
    u64 *top;
    u8 *space;
    void *extended;
    PvaInput input;
    PvaSurface *surface;
    u64 frames,deadline,spent,save_after;
    u8 identity[32];
    char package_name[FS_NAME];
    u32 preemptions,watchdog;
    bool active,waiting,closed,worker;
    const char *error;
} Task;
const Task *user_details(int id);
bool task_start(Task *t,const void *binary,size_t n);
bool task_start_named(Task *t,const void *binary,size_t n,const char *name);
bool task_run(Task *t);
bool task_worker_start(Task *t,const void *binary,size_t n);
bool task_worker_step(Task *t);
void *task_worker_memory(Task *t,size_t size);
int task_worker_poll(Task *t,int interrupts);
void task_stop(Task *t);
u64 *kernel_map(void);
bool user_nx(void);
void enter_user(Registers *r,u64 map);
void interrupt_entry(u64 *frame);
