#include "storage.h"
#include "io.h"
typedef struct {u16 port,ctl;u8 slave;bool lba48;u8 unit;} Ide;
static void ata_string(char *d,const u16 *words,int n){
    for(int i=0;i<n;i++){d[i*2]=words[i]>>8;d[i*2+1]=words[i];}
    n*=2;while(n&&d[n-1]==' ')n--;d[n]=0;
}
bool ata_identity(Drive *d,const u16 *id){
    /* IDENTIFY itself is 512 bytes. Data commands use the reported logical block. */
    if((id[0]&0x8000)||!(id[49]&(1<<9)))return false;
    d->logical_bytes=512;
    if((id[106]&0xd000)==0x5000){
        if(id[118]||(id[117]!=256&&id[117]!=2048))return false;
        d->logical_bytes=id[117]*2;
    }
    ata_string(d->model,id+27,20);ata_string(d->serial,id+10,10);
    if(id[83]&(1<<10))memcpy(&d->sectors,id+100,sizeof(u64));
    else d->sectors=id[60]|((u32)id[61]<<16);
    if(!d->sectors||d->sectors>0x1000000000000ull)return false;
    d->sectors*=d->logical_bytes/512;
    return true;
}
static void settle(Ide *c){for(int i=0;i<4;i++)in8(c->ctl);}
static bool wait_ata(Ide *c,bool data,int ms){
    u64 end=millis()+ms;
    do{
        u8 s=in8(c->port+7);if(!s||s==255)return false;
        if(!(s&0x80)){
            if(s&0x21)return false;
            if(!data||(s&8))return true;
        }
        relax();
    }while(millis()<end);
    return false;
}
static bool select_ide(Ide *c,u8 head){
    u64 end=millis()+500;
    u8 s;
    while(((s=in8(c->ctl))&0x80)&&s!=255){if(millis()>end)return false;relax();}
    out8(c->port+6,head|(c->slave<<4));settle(c);
    end=millis()+500;while(in8(c->ctl)&0x80){if(millis()>end)return false;relax();}
    return true;
}
static bool flush(void *ctx){
    Ide *c=ctx;
    if(!select_ide(c,0xe0))return false;
    out8(c->port+7,c->lba48?0xea:0xe7);settle(c);return wait_ata(c,false,5000);
}
static bool transfer(void *ctx,u64 l,u32 n,void *buf,bool wr){
    Ide *c=ctx;u16 p=c->port;
    if(l%c->unit||n%c->unit)return false;
    l/=c->unit;n/=c->unit;
    bool ext=l+n>0x10000000;
    if(ext&&!c->lba48)return false;
    if(!select_ide(c,ext?0xe0:0xe0|((l>>24)&15)))return false;
    if(ext){out8(p+2,n>>8);out8(p+3,l>>24);out8(p+4,l>>32);out8(p+5,l>>40);}
    out8(p+2,n);out8(p+3,l);out8(p+4,l>>8);out8(p+5,l>>16);
    out8(p+7,wr?(ext?0x34:0x30):(ext?0x24:0x20));
    settle(c);
    u16 *b=buf;
    for(u32 i=0;i<n;i++){
        if(!wait_ata(c,true,2500))return false;
        size_t num=256*c->unit;
        if(wr)__asm__ volatile("rep outsw":"+S"(b),"+c"(num):"d"(p):"memory");
        else __asm__ volatile("rep insw":"+D"(b),"+c"(num):"d"(p):"memory");
        settle(c);
    }
    return wait_ata(c,false,3000);
}
static void probe(u16 port,u16 ctl,int slave){
    Ide c={port,ctl,slave,false,1};
    out8(ctl,2);
    if(!select_ide(&c,0xa0))return;
    for(int i=2;i<=5;i++)out8(port+i,0);
    out8(port+7,0xec);settle(&c);
    if(!wait_ata(&c,true,500))return;
    u16 data[256];
    for(int i=0;i<256;i++)data[i]=in16(port);
    Drive d={.transfer=transfer,.flush=flush};
    if(!ata_identity(&d,data))return;
    c.unit=d.logical_bytes/512;
    c.lba48=!!(data[83]&(1<<10));COPY(d.bus,"IDE");
    d.ctx=alloc(sizeof c,8);memcpy(d.ctx,&c,sizeof c);drive_add(&d);
}
void ata_detect(Pci *p){
    for(int s=0;s<2;s++){
        bool native=p->pi&(1<<(2*s));
        u16 base=native?(p->bar[s*2]&~3u):s?0x170:0x1f0;
        u16 ctl=native?(p->bar[s*2+1]&~3u)+2:s?0x376:0x3f6;
        if(!base||!ctl)continue;
        probe(base,ctl,0);probe(base,ctl,1);
    }
}
