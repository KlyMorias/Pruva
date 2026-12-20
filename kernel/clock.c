/* Resolve the TSC frequency using architectural information or one of
 * three independent reference clocks. Only the measured rate is used
 * after boot. The local interrupt source is selected separately. */
#include "platform.h"
#include "firmware.h"
#include "io.h"
char cpu_name[64];
u32 tsc_mhz;
static u64 tsc_boot,idle_cycles,random_state;
static volatile u32 *hpet;
static u32 rate(u64 hz){
    return hz>=20000000ull&&hz<=10000000000ull?(hz+500000)/1000000:0;
}
static u32 read_counter(void){
    return hpet?hpet[0xf0/4]:in32(acpi.pm_timer);
}
static u32 sample(u32 hz,u32 mask){
    u32 target=hz/200;
    u32 start=read_counter(),elapsed=0;
    u64 before=tsc(),end=before+150000000;
    for(int i=0;i<500000;i++){
        elapsed=(read_counter()-start)&mask;
        if(elapsed>=target)break;
        if(tsc()>=end)return 0;
        relax();
    }
    u64 cycles=tsc()-before;
    if(elapsed<target||elapsed>hz/10||cycles>1000000000)return 0;
    return rate((cycles*hz)/elapsed);
}
static u32 reference(u32 hz,u32 mask){
    int a=sample(hz,mask);
    if(!a)return 0;
    int b=sample(hz,mask),c=sample(hz,mask);
    if(!b||!c)return 0;
    int low=min(a,min(b,c)),high=max(a,max(b,c)),mid=a+b+c-low-high;
    if(min(mid-low,high-mid)>mid/50+1)return 0;
    return mid;
}
static u32 hpet_rate(void){
    if(!acpi.hpet||(acpi.hpet&1023))return 0;
    hpet=map_mmio(acpi.hpet,1024);
    if(!hpet)return 0;
    u32 period=hpet[1],config=hpet[4];
    u32 mhz=0;
    if(period>=1000000&&period<=100000000&&config!=0xffffffff){
        if(!(config&1)){hpet[4]=config|1;barrier();}
        mhz=reference(1000000000000000ull/period,0xffffffffu);
        if(!(config&1)){hpet[4]=config;barrier();}
    }
    hpet=NULL;
    return mhz;
}
static u32 pit_rate(void){
    u8 saved=in8(0x61),ctrl=saved&~3;
    if(saved==255)return 0;
    out8(0x61,ctrl);out8(0x43,0xb0);
    out8(0x42,23864&255);out8(0x42,23864>>8);
    u64 start=tsc();out8(0x61,ctrl|1);
    int n=2000000;
    while(!(in8(0x61)&0x20)&&--n)relax();
    u64 duration=tsc()-start;
    out8(0x61,saved);
    return n?rate(duration*50):0;
}
void clock_init(void){
    u32 q[4];cpuid(0x80000000,0,q);
    char info[49]={0};
    if(q[0]>=0x80000004){
        for(u32 i=0;i<3;i++){cpuid(0x80000002+i,0,q);memcpy(info+16*i,q,16);}
    }
    char *name=info;while(*name==' ')name++;
    COPY(cpu_name,*name?name:"x86-64");
    cpuid(0,0,q);u32 leaf=q[0];
    const char *source="CPUID";
    if(leaf>=0x15){
        cpuid(0x15,0,q);
        if(q[0]&&q[1]&&q[2])tsc_mhz=rate((u64)q[2]*q[1]/q[0]);
    }
    if(!tsc_mhz){source="HPET";tsc_mhz=hpet_rate();}
    if(!tsc_mhz&&acpi.pm_timer){source="ACPI PM";tsc_mhz=reference(3579545,0xffffff);}
    if(!tsc_mhz){source="PIT";tsc_mhz=pit_rate();}
    if(!tsc_mhz&&leaf>=0x16){
        cpuid(0x16,0,q);source="CPUID base";
        tsc_mhz=rate((u64)q[0]*1000000);
    }
    if(!tsc_mhz){source="estimated";tsc_mhz=2000;}
    tsc_boot=tsc();random_state=tsc_boot|1;
    logf_("CPU: %s TSC=%u MHz (%s)\n",cpu_name,tsc_mhz,source);
}
u64 millis(void){return (tsc()-tsc_boot)/(tsc_mhz*1000ull);}
void delay_us(u32 us){u64 end=tsc()+(u64)tsc_mhz*us;while(tsc()<end)relax();}
u64 cpu_idle_ms(void){return idle_cycles/(tsc_mhz*1000ull);}
void cpu_idle(void){
    u64 begin=tsc();
    if(use_irq_timer)__asm__ volatile("sti; hlt":::"memory");
    else delay_us(150);
    idle_cycles+=tsc()-begin;
}
u32 random32(void){
    u64 x=random_state^tsc();x^=x<<13;x^=x>>7;x^=x<<17;random_state=x;return x>>16;
}
