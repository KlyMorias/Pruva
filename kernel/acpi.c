/* Small, read-only early ACPI parser. Nothing in the AML stream is
 * executed. Accept only literal sleep type packages. */
#include "firmware.h"

Acpi acpi;
static u32 word32(const u8 *p){u32 n;memcpy(&n,p,4);return n;}
static u64 word64(const u8 *p){u64 n;memcpy(&n,p,8);return n;}
static bool check(const u8 *p,u32 n){
    u8 sum=0;
    while(n--)sum+=*p++;
    return sum==0;
}
static bool header(const u8 *t,const char *type,u32 n){
    return t&&n>=36&&n<0x200000&&!memcmp(t,type,4)&&word32(t+4)==n&&check(t,n);
}
static bool readable(u64 a,u32 n){
    if(a<4096||a+n<a||a+n>0x100000000ull)return false;
    if(a<boot->arena+((u64)boot->arena_mib<<20)&&a+n>boot->arena)return false;
    if(a<boot->framebuffer+boot->fb_bytes&&a+n>boot->framebuffer)return false;
    return true;
}
static bool table(const u8 *t,const char *type){
    if(!readable((u64)t,36)||memcmp(t,type,4))return false;
    u32 n=word32(t+4);
    return readable((u64)t,n)&&header(t,type,n);
}
static u64 acpi_find(u64 start,u64 end){
    for(u64 a=start;a+20<=end;a+=16)
        if(!memcmp((void*)a,"RSD PTR ",8)&&check((void*)a,20))return a;
    return 0;
}
static void add_cpu(Acpi *out,u32 id){
    if(id==0xffffffffu||out->count>=64)return;
    for(u32 i=0;i<out->count;i++)if(out->id[i]==id)return;
    out->id[out->count++]=id;
}
bool acpi_topology(Acpi *out,const u8 *t,u32 n){
    if(n<44||!header(t,"APIC",n))return false;
    Acpi copy=*out;
    copy.legacy_pic=!!(word32(t+40)&1);
    copy.count=0;
    for(u32 i=44;i<n;){
        if(n-i<2)return false;
        u32 kind=t[i],len=t[i+1];
        if(len<2||len>n-i)return false;
        if(kind==0){
            if(len<8)return false;
            if((word32(t+i+4)&1)&&t[i+3]!=255)add_cpu(&copy,t[i+3]);
        }else if(kind==9){
            if(len<16)return false;
            if(word32(t+i+8)&1)add_cpu(&copy,word32(t+i+4));
        }
        i+=len;
    }
    *out=copy;return true;
}
static int aml_number(const u8 **src,const u8 *end){
    const u8 *p=*src;
    if(p>=end)return -1;
    int tag=*p++;
    if(tag==0||tag==1){*src=p;return tag;}
    int bytes=tag==10?1:tag==11?2:tag==12?4:tag==14?8:0;
    if(!bytes||end-p<bytes)return -1;
    for(int i=1;i<bytes;i++)if(p[i])return -1;
    *src=p+bytes;return p[0];
}
bool acpi_power(Acpi *out,const u8 *t,u32 n){
    if(!header(t,"DSDT",n))return false;
    for(u32 j=37;j+8<n;j++){
        if(memcmp(t+j,"_S5_",4)||t[j+4]!=0x12)continue;
        if(t[j-1]!=0x08&&!(j>=38&&t[j-2]==0x08&&t[j-1]=='\\'))continue;
        const u8 *p=t+j+5;
        u32 extra=p[0]>>6,length=p[0]&(extra?15:63);
        if(t+n-p<1+extra)continue;
        for(u32 k=0;k<extra;k++)length|=(u32)p[k+1]<<(4+8*k);
        if(length<4+extra||length>(u32)(t+n-p))continue;
        const u8 *end=p+length;
        p+=1+extra;
        if(*p++<2)continue;
        int a=aml_number(&p,end),b=aml_number(&p,end);
        if(a<0||b<0||a>7||b>7)continue;
        out->s5a=a<<10;out->s5b=b<<10;return true;
    }
    return false;
}
static u16 reg_port(const u8 *f,u32 n,u32 legacy,u32 extended){
    u64 port=word32(f+legacy);
    if(n>=extended+12&&f[extended]==1&&!f[extended+2]&&word64(f+extended+4))
        port=word64(f+extended+4);
    return port<65536?(u16)port:0;
}
static void fixed_info(const u8 *f){
    u32 len=word32(f+4);
    if(len<90)return;
    if(len>=129&&f[116]==1&&!f[118]&&word64(f+120)<65536){
        acpi.reset_port=word64(f+120);acpi.reset_value=f[128];
    }
    if(len>=116&&(word32(f+112)&(1u<<20)))return; /* hardware-reduced ACPI */
    acpi.pm_timer=reg_port(f,len,76,208);
    const u8 *d=(void*)(u64)word32(f+40);
    if(len>=148&&word64(f+140)&&table((void*)word64(f+140),"DSDT"))d=(void*)word64(f+140);
    if(!table(d,"DSDT")||!acpi_power(&acpi,d,word32(d+4)))return;
    acpi.pm1a=reg_port(f,len,64,172);acpi.pm1b=reg_port(f,len,68,184);
    acpi.smi=word32(f+48);acpi.enable=f[52];
    logf_("ACPI S5 PM=%x/%x types=%d,%d\n",acpi.pm1a,acpi.pm1b,acpi.s5a>>10,acpi.s5b>>10);
}
void firmware_init(void){
    acpi.legacy_pic=true;
    u64 addr=boot->rsdp;
    if(!readable(addr,36)){
        u16 ebda;__asm__ volatile("movw 0x40e,%0":"=r"(ebda));
        addr=ebda>=0x8000&&ebda<=0x9fc0?acpi_find((u64)ebda*16,(u64)ebda*16+1024):0;
        if(!addr)addr=acpi_find(0xe0000,0x100000);
    }
    if(!addr)return;
    const u8 *r=(void*)addr;
    if(memcmp(r,"RSD PTR ",8)||!check(r,20))return;
    bool ext=r[15]>=2&&word32(r+20)==36&&check(r,36)&&table((void*)word64(r+24),"XSDT");
    const u8 *root=(void*)(ext?word64(r+24):word32(r+16));
    if(!ext&&!table(root,"RSDT"))return;
    u32 size=ext?8:4;
    for(u32 i=36;i+size<=word32(root+4);i+=size){
        const u8 *f=(void*)(ext?word64(root+i):word32(root+i));
        if(table(f,"FACP"))fixed_info(f);
        else if(table(f,"APIC"))acpi_topology(&acpi,f,word32(f+4));
        else if(table(f,"HPET")&&word32(f+4)>=56&&!f[40]&&!f[42])
            acpi.hpet=word64(f+44);
    }
    logf_("ACPI: processors=%u PIC=%d HPET=%lx PM-timer=%x\n",acpi.count,
          acpi.legacy_pic,acpi.hpet,acpi.pm_timer);
}
