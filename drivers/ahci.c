#include "io.h"
#include "storage.h"
#include "platform.h"
typedef volatile u32 Reg;
typedef struct {
    Reg *p;
    u8 *cmd,*fb,*tbl,*buf;
    bool ext;
    u8 unit;
} Ahci;
enum { CLB=0, FB=2, IS=4, IE=5, CMD=6, TFD=8, SIG=9, SSTS=10, SERR=12, SACT=13, CI=14 };
static bool wait_reg(Reg *r,u32 mask,u32 target,int ms){
    u64 end=millis()+ms;
    do{if((*r&mask)==target)return true;relax();}while(millis()<end);
    return false;
}
static bool execute(Ahci *a,u8 command,u64 l,u32 n,void *buf,bool wr){
    Reg *p=a->p;
    if(!wait_reg(p+TFD,0x88,0,1500)||p[CI]||p[SACT])return false;
    if(n>IO_SECTORS)return false;
    u32 size=n*512;
    if(wr&&n)memcpy(a->buf,buf,size);
    memset(a->tbl,0,256);
    u32 *h=(u32*)a->cmd;
    h[0]=5|(wr?1<<6:0)|(n?1<<16:0);h[1]=0;h[2]=(u64)a->tbl;h[3]=(u64)a->tbl>>32;
    u8 *fis=a->tbl;
    fis[0]=0x27;fis[1]=0x80;fis[2]=command;
    if(command!=0xec){
        if(!a->unit||l%a->unit||n%a->unit)return false;
        l/=a->unit;n/=a->unit;
        fis[4]=l;fis[5]=l>>8;fis[6]=l>>16;fis[7]=0x40;
        if(a->ext){fis[8]=l>>24;fis[9]=l>>32;fis[10]=l>>40;}
        else fis[7]|=(l>>24)&15;
        fis[12]=n;fis[13]=n>>8;
    }
    if(n){
        u32 *pr=(u32*)(a->tbl+128);pr[0]=(u64)a->buf;pr[1]=(u64)a->buf>>32;pr[3]=size-1;
    }
    p[IS]=~0u;p[SERR]=~0u;barrier();p[CI]=1;
    if(!wait_reg(p+CI,1,0,5000)||(p[IS]&(1<<30))||(p[TFD]&0x21))return false;
    barrier();
    if(n&&((volatile u32*)h)[1]!=size)return false;
    if(n&&!wr)memcpy(buf,a->buf,size);
    return true;
}
static bool transfer(void *ctx,u64 l,u32 n,void *buf,bool wr){
    Ahci *c=ctx;
    if(!c->ext&&l+n>0x10000000ull*c->unit)return false;
    return execute(c,wr?(c->ext?0x35:0xca):(c->ext?0x25:0xc8),l,n,buf,wr);
}
static bool flush(void *ctx){Ahci *c=ctx;return execute(c,c->ext?0xea:0xe7,0,0,NULL,false);}
static void probe(Reg *port){
    if((port[SSTS]&15)!=3||drive_count>=MAX_DRIVES)return;
    if(port[SIG]==0xeb140101||port[SIG]==0x96690101)return;
    port[IE]=0;port[CMD]&=~1u;
    if(!wait_reg(port+CMD,1u<<15,0,500))return;
    port[CMD]&=~(1u<<4);
    if(!wait_reg(port+CMD,1u<<14,0,500))return;
    Ahci *a=alloc(sizeof *a,16);a->p=port;
    a->cmd=alloc(1024,1024);a->fb=alloc(256,256);a->tbl=alloc(256,128);a->buf=alloc(IO_SECTORS*512,4096);
    port[CLB]=(u64)a->cmd;port[CLB+1]=(u64)a->cmd>>32;
    port[FB]=(u64)a->fb;port[FB+1]=(u64)a->fb>>32;
    port[SERR]=~0u;port[IS]=~0u;port[CMD]|=0x10;port[CMD]|=1;
    u16 id[256];
    if(!execute(a,0xec,0,1,id,false))return;
    Drive d={.ctx=a,.transfer=transfer,.flush=flush};
    if(!ata_identity(&d,id))return;
    a->unit=d.logical_bytes/512;
    COPY(d.bus,"SATA");a->ext=!!(id[83]&(1<<10));drive_add(&d);
}
void ahci_detect(Pci *p){
    if(!p->bar[5]||(p->bar[5]&1))return;
    pci_enable(p,false);
    Reg *h=map_mmio(p->bar[5],0x2000);if(!h||h[0]==~0u)return;
    if(h[9]&1){
        h[10]|=2;if(!wait_reg(h+10,17,0,2500))return;
    }
    h[1]=(h[1]|0x80000000u)&~2u;
    u32 pi=h[3];
    for(int i=0;i<32;i++)if(pi&(1u<<i))probe(h+64+32*i);
}
