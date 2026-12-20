#include "platform.h"
#include "io.h"
#include "task.h"
#include "firmware.h"
#include "parallel.h"

static u64 *pml4;
static bool has_pat;
volatile u64 timer_ticks;
static u64 gdt[7]={
    0,0x00af9a000000ffff,0x00cf92000000ffff,
    0x00cff2000000ffff,0x00affa000000ffff,0,0
};
typedef struct PACK {
    u32 reserved;
    u64 rsp[3],unused,ist[7],pad;
    u16 zero,iomap;
} Tss;
_Static_assert(sizeof(Tss)==104,"64-bit TSS");
static Tss tss;
static u8 supervisor_stack[4096+32768] ALIGN(4096);
static u8 emergency_stack[16384] ALIGN(16);
static bool nx;
u64 *kernel_map(void){return pml4;}
bool user_nx(void){return nx;}
typedef struct PACK { u16 limit;u64 base; } DT;
typedef struct PACK { u16 low,cs; u8 ist,flags; u16 mid; u32 high,zero; } Gate;
static Gate idt[256] ALIGN(16);
extern u8 vectors[];
extern void cpu_load(DT *,DT *);
static u64 *child(u64 *tbl,u32 idx) {
    if(!(tbl[idx]&1))tbl[idx]=(u64)alloc(4096,4096)|3;
    return (u64*)(tbl[idx]&~4095ull);
}
#define NX (1ull<<63)
#define PAGE_ADDR 0x000ffffffffff000ull
static u64 data_flags;
/* Identity map the low 4 GiB for firmware tables and DMA. The default
 * large pages are supervisor-only and never executable when NX exists.
 * Split only those 2 MiB mappings that need finer permissions. */
static u64 *page_entry(u64 addr){
    u64 *pdpt=child(pml4,(addr>>39)&511);
    u64 *pd=child(pdpt,(addr>>30)&511);
    u64 *large=&pd[(addr>>21)&511];
    if(*large&128){
        u64 *pt=alloc(4096,4096);
        u64 base=*large&PAGE_ADDR&~0x1fffffull;
        u64 props=*large&(NX|0x1f);
        for(int i=0;i<512;i++)pt[i]=(base+4096*i)|props;
        *large=(u64)pt|3;
    }
    u64 *pt=child(pd,(addr>>21)&511);
    return &pt[(addr>>12)&511];
}
static void protect(u64 low,u64 high,u64 flags){
    for(u64 p=low&~4095ull;p<high;p+=4096)*page_entry(p)=flags?(p|flags):0;
}
static void activate_pages(void){
    __asm__ volatile("mov %0,%%cr3"::"r"(pml4):"memory");
}
static bool outside_kernel(u64 addr,u64 n){
    if(addr<0x100000||!n||addr>=(1ull<<47)||n>(1ull<<47)-addr)return false;
    if(addr<boot->arena+((u64)boot->arena_mib<<20)&&addr+n>boot->arena)return false;
    /* This complete PML4 slot belongs to process-private mappings. */
    if(addr<PVA_BASE+(1ull<<39)&&addr+n>PVA_BASE)return false;
    return true;
}
void *map_mmio(u64 addr,u64 n){
    if(n>(64ull<<20)||!outside_kernel(addr,n))return NULL;
    u64 end=boot->framebuffer+(u64)boot->pitch*boot->height*4;
    if((addr&~4095ull)<align_up(end,4096)&&addr+n>(boot->framebuffer&~4095ull))return NULL;
    protect(addr,addr+n,data_flags|24);
    activate_pages();
    return (void*)addr;
}
extern u8 __text_end[],__readonly_end[],__bss_end[];
static void protect_kernel(BootInfo *b){
    u64 base=b->arena;
    if((base&4095)||(u64)__bss_end>base+MAX_KERNEL)panic("Kernel layout");
    for(u64 p=0;p<0x100000000ull;p+=0x200000){
        u64 *pdpt=child(pml4,0);
        u64 *pd=child(pdpt,(p>>30)&511);
        pd[(p>>21)&511]=p|data_flags|128;
    }
    u64 ro=(data_flags&~2ull);
    protect(base,(u64)__text_end,1);
    protect((u64)__text_end,(u64)__readonly_end,ro);
    protect(base+MAX_KERNEL,base+MAX_KERNEL+4096,0);
    protect((u64)supervisor_stack,(u64)supervisor_stack+4096,0);
    protect(base+BOOT_INFO_OFF,base+HEAP_OFF,ro);
    u64 n=(u64)b->pitch*b->height*4;
    if(!outside_kernel(b->framebuffer,n)||n>(128ull<<20))panic("Framebuffer");
    /* On a 4 KiB leaf PTE the PAT selector is bit 7. */
    protect(b->framebuffer,b->framebuffer+n,data_flags|(has_pat?128:24));
}
void init_memory(BootInfo *b){
    arena_init();
    pml4=alloc(4096,4096);

    u32 ext[4];cpuid(0x80000001,0,ext);
    nx=!!(ext[3]&(1<<20));
    data_flags=3|(nx?NX:0);
    /* User programs use the explicit INT gate. Do not inherit an enabled
     * SYSCALL target or CPU-specific segment-base state from firmware. */
    u64 efer=msr_read(0xc0000080);
    msr_write(0xc0000080,(efer&~1ull)|(nx?1ull<<11:0));
    /* Do not give an application a firmware segment base. */
    msr_write(0xc0000100,0);msr_write(0xc0000101,0);msr_write(0xc0000102,0);
    u64 cr0,cr4;
    __asm__ volatile("mov %%cr0,%0":"=r"(cr0));
    __asm__ volatile("mov %0,%%cr0"::"r"(cr0|(1ull<<16)):"memory");
    __asm__ volatile("mov %%cr4,%0":"=r"(cr4));
    cr4&=~((1ull<<16)|(1ull<<18)|(1ull<<7));
    __asm__ volatile("mov %0,%%cr4"::"r"(cr4):"memory");
    u32 q[4];cpuid(1,0,q);
    if(q[3]&(1<<11))msr_write(0x174,0); /* SYSENTER_CS */
    has_pat=!!(q[3]&(1<<16));
    if(has_pat){
        /* PAT entry 4 is WC. Set it before switching to our own page tables.
         * All specially attributed device pages are 4 KiB. */
        u64 pat=msr_read(0x277);
        msr_write(0x277,(pat&~(255ull<<32))|(1ull<<32));
    }
    protect_kernel(b);
    activate_pages();
    cpuid(0,0,q);
    if(q[0]>=7){
        cpuid(7,0,q);
        if(q[1]&(1u<<7))cr4|=1ull<<20; /* SMEP */
        if(q[1]&(1u<<20))cr4|=1ull<<21; /* SMAP */
        __asm__ volatile("mov %0,%%cr4"::"r"(cr4):"memory");
        if(cr4&(1ull<<21))__asm__ volatile("clac":::"cc");
    }
    logf_("Paging: WP=1 NX=%d SMEP=%d SMAP=%d guard=1\n",nx,!!(cr4&(1ull<<20)),!!(cr4&(1ull<<21)));
}

void print_trap(u64 *r){
    u64 fault;__asm__ volatile("mov %%cr2,%0":"=r"(fault));
    logf_("PANIC cpu vector=%lu error=%lx rip=%lx offset=%lx cr2=%lx\n",r[0],r[1],r[2],r[2]-boot->arena,fault);
    panic("Islemci hatasi");
}
__attribute__((target("general-regs-only"))) void interrupt_entry(u64 *r){
    u64 vec=r[0];
    if(vec<32)print_trap(r);
    if(vec==LAPIC_TIMER_VECTOR){timer_ticks++;local_eoi();return;}
    if(vec==LAPIC_WORK_VECTOR){local_eoi();return;}
    if(vec==32)timer_ticks++;
    if(vec>=40 && vec<48)__asm__ volatile("outb %%al,$0xa0"::"a"((u8)32));
    if(vec>=32 && vec<48)__asm__ volatile("outb %%al,$0x20"::"a"((u8)32));
}
static void descriptors(void){
    for(int i=0;i<256;i++){
        u64 a=(u64)vectors+i*16;
        idt[i]=(Gate){a,8,0,0x8e,a>>16,a>>32,0};
    }
    idt[0x81].flags=0xee;
    idt[8].ist=1;
    tss.ist[0]=(u64)(emergency_stack+sizeof emergency_stack);
    tss.rsp[0]=(u64)(supervisor_stack+sizeof supervisor_stack);
    tss.iomap=sizeof(Tss);
    u64 addr=(u64)&tss;
    gdt[5]=(sizeof(Tss)-1)|((addr&0xffffff)<<16)|(0x89ull<<40)|((addr&0xff000000ull)<<32);
    gdt[6]=addr>>32;
    DT gd={sizeof(gdt)-1,(u64)gdt},id={sizeof(idt)-1,(u64)idt};
    cpu_load(&gd,&id);
    __asm__ volatile("ltr %%ax"::"a"((u16)0x28):"memory");
}
typedef struct ALIGN(64) {
    Tss tss;
    u64 gdt[7];
    u8 emergency[16384];
} Secondary;
static Secondary *secondary;
void *processor_stack(void){
    if(!secondary)secondary=alloc(sizeof(Secondary)*(PROCESSOR_LIMIT-1),64);
    u8 *region=alloc(4096+96*1024,4096);
    protect((u64)region,(u64)region+4096,0);
    activate_pages();
    return region+4096+96*1024;
}
void processor_descriptors(int index){
    Secondary *s=secondary+index-1;
    memcpy(s->gdt,gdt,5*8);
    s->tss.ist[0]=(u64)(s->emergency+sizeof s->emergency);
    s->tss.iomap=sizeof(Tss);
    u64 addr=(u64)&s->tss;
    s->gdt[5]=(sizeof(Tss)-1)|((addr&0xffffff)<<16)|(0x89ull<<40)|((addr&0xff000000ull)<<32);
    s->gdt[6]=addr>>32;
    DT gd={sizeof(s->gdt)-1,(u64)s->gdt},id={sizeof(idt)-1,(u64)idt};
    cpu_load(&gd,&id);
    __asm__ volatile("ltr %%ax"::"a"((u16)0x28):"memory");
    if(has_pat){
        u64 pat=msr_read(0x277);
        msr_write(0x277,(pat&~(255ull<<32))|(1ull<<32));
    }
    u32 q[4];cpuid(0,0,q);
    if(q[0]>=7){
        u64 cr4;__asm__ volatile("mov %%cr4,%0":"=r"(cr4));
        cpuid(7,0,q);
        if(q[1]&(1u<<7))cr4|=1ull<<20;
        if(q[1]&(1u<<20))cr4|=1ull<<21;
        __asm__ volatile("mov %0,%%cr4"::"r"(cr4):"memory");
    }
}
void protect_startup_page(u64 a,bool executable){
    if(a!=boot->startup_page||a<0x1000||a>0x9f000||(a&4095))panic("AP sayfasi");
    protect(a,a+4096,executable?1:data_flags);
    activate_pages();
}
void platform_init(void){
    descriptors();init_memory(boot);firmware_init();clock_init();
    /* The loader-independent EBDA lookup was the final use of page zero. */
    protect(0,4096,0);activate_pages();
    timer_init();
    parallel_init();
}
NORETURN void reboot(void) {
    speaker_stop();logf_("RESET requested\n");
    if(acpi.reset_port){out8(acpi.reset_port,acpi.reset_value);delay_us(150000);}
    out8(0xcf9,2);out8(0xcf9,6);delay_us(150000);
    out8(0x64,0xfe);delay_us(150000);
    DT zero={0};__asm__ volatile("cli; lidt %0; int3"::"m"(zero));
    for(;;)__asm__ volatile("hlt");
}
NORETURN void poweroff(void) {
    speaker_stop();logf_("S5 requested\n");
    u16 pm1a=acpi.pm1a,pm1b=acpi.pm1b;
    u32 smi=acpi.smi;
    u8 enable=acpi.enable;
    if(pm1a){
        if(!(in16(pm1a)&1)&&smi&&smi<65536&&enable){
            out8(smi,enable);
            for(int n=0;n<1000&&!(in16(pm1a)&1);n++)delay_us(1000);
        }
        if(pm1b)out16(pm1b,acpi.s5b|0x2000);
        out16(pm1a,acpi.s5a|0x2000);
        delay_us(200000);
    }
    for(;;)__asm__ volatile("cli; hlt");
}
void speaker_stop(void){out8(0x61,in8(0x61)&~3);}
void tone(u32 hz){
    if(hz<20 || hz>20000){speaker_stop();return;}
    u32 d=1193182/hz;out8(0x43,0xb6);out8(0x42,d);out8(0x42,d>>8);
    out8(0x61,in8(0x61)|3);
}
