/* The periodic timer belongs to the boot processor. Other device drivers
 * use polled queues, so a local timer needs neither IRQ0 nor an I/O APIC
 * override. A delivered interrupt is required before allowing user mode. */
#include "platform.h"
#include "firmware.h"
#include "io.h"

bool use_irq_timer;
extern volatile u64 timer_ticks;
static volatile u32 *local;
static bool extended,running;
enum {
    TPR=0x80,EOI=0xb0,SVR=0xf0,LVT_TIMER=0x320,
    INITIAL=0x380,CURRENT=0x390,DIVIDE=0x3e0,
    MASKED=1u<<16,PERIODIC=1u<<17
};
static u32 read_reg(u32 reg){
    return extended?(u32)msr_read(0x800+reg/16):local[reg/4];
}
static void write_reg(u32 reg,u32 value){
    if(extended)msr_write(0x800+reg/16,value);
    else{local[reg/4]=value;(void)local[0x20/4];}
}
__attribute__((target("general-regs-only"))) void local_eoi(void){
    /* May interrupt kernel code with live vector registers. */
    if(extended)__asm__ volatile("wrmsr"::"c"(0x80b),"a"(0),"d"(0):"memory");
    else if(local)local[EOI/4]=0;
}
static void pic(u16 port,u8 v){out8(port,v);out8(0x80,0);}
static bool verify(void){
    u64 begin=timer_ticks;
    __asm__ volatile("sti":::"memory");
    delay_us(28000);
    __asm__ volatile("cli":::"memory");
    return timer_ticks-begin>=2;
}
static bool start_local(void){
    u32 q[4];cpuid(1,0,q);
    if(!(q[3]&(1u<<9)))return false;
    u64 base=msr_read(0x1b);
    if(!(base&(1<<11)))return false;
    extended=(base&(1<<10))!=0;
    if(!extended){
        local=map_mmio(base&0x000ffffffffff000ull,4096);
        if(!local)return false;
    }
    u32 version=read_reg(0x30);
    if(!version||version==0xffffffff)return false;
    u32 svr=read_reg(SVR),tpr=read_reg(TPR);
    write_reg(LVT_TIMER,MASKED|LAPIC_TIMER_VECTOR);
    write_reg(SVR,(svr&~255u)|0x100|LAPIC_SPURIOUS_VECTOR);
    write_reg(TPR,0);
    write_reg(DIVIDE,3); /* Divide the APIC input clock by sixteen. */
    write_reg(INITIAL,0xffffffffu);
    u64 start=tsc();
    u32 from=read_reg(CURRENT);
    delay_us(10000);
    u32 to=read_reg(CURRENT);
    u64 duration=tsc()-start;
    u64 count=(duration&&from>to)?(u64)(from-to)*tsc_mhz*4000/duration:0;
    if(count>=64&&count<0x10000000){
        write_reg(LVT_TIMER,PERIODIC|LAPIC_TIMER_VECTOR);
        write_reg(INITIAL,count);
        if(verify()){
            logf_("Timer: %s periodic count=%lu ticks=%lu IRQ idle=1\n",
                  extended?"x2APIC":"xAPIC",count,timer_ticks);
            return true;
        }
    }
    write_reg(LVT_TIMER,MASKED|LAPIC_TIMER_VECTOR);
    write_reg(INITIAL,0);
    write_reg(TPR,tpr);
    write_reg(SVR,svr);
    return false;
}
void timer_init(void){
    if(acpi.legacy_pic){
        pic(0x20,17);pic(0xa0,17);pic(0x21,32);pic(0xa1,40);
        pic(0x21,4);pic(0xa1,2);pic(0x21,1);pic(0xa1,1);
        pic(0x21,0xff);pic(0xa1,0xff);
    }
    use_irq_timer=running=start_local();
    if(!use_irq_timer&&acpi.legacy_pic){
        out8(0x43,0x34);out8(0x40,4773&255);out8(0x40,4773>>8);
        pic(0x21,0xfe);
        use_irq_timer=verify();
        logf_("Timer: PIT ticks=%lu IRQ idle=%d\n",timer_ticks,use_irq_timer);
    }
    if(!use_irq_timer)logf_("Timer: interrupts unavailable, polling only\n");
    __asm__ volatile("sti":::"memory");
}

bool apic_running(void){return running;}
u32 apic_read_id(void){
    u32 id=read_reg(0x20);
    return extended?id:id>>24;
}
static bool ready(void){
    if(extended)return true;
    u64 end=tsc()+(u64)tsc_mhz*2500;
    while(read_reg(0x300)&(1u<<12)){
        if(tsc()>=end)return false;
        relax();
    }
    return true;
}
bool apic_send(u32 id,u32 command){
    if(!running||(!extended&&id>=255)||!ready())return false;
    if(extended)msr_write(0x830,((u64)id<<32)|command);
    else{
        write_reg(0x310,id<<24);
        write_reg(0x300,command);
    }
    return ready();
}
void apic_worker_init(void){
    u64 base=msr_read(0x1b);
    if(extended&&!(base&(1u<<10)))msr_write(0x1b,base|(3u<<10));
    write_reg(LVT_TIMER,MASKED|LAPIC_TIMER_VECTOR);
    write_reg(0x350,MASKED);
    write_reg(0x360,MASKED);
    write_reg(SVR,0x100|LAPIC_SPURIOUS_VECTOR);
    write_reg(TPR,0);
}
