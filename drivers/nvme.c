/* NVMe 1.x. One polled queue pair per controller. Each request owns the
 * bounce buffer until the controller posts the matching completion. */
#include "storage.h"
#include "platform.h"
#include "io.h"
typedef volatile u32 Reg;
typedef struct {
    u32 *sq;Reg *cq,*sq_db,*cq_db;
    u16 tail,head,count,id,phase;
} Queue;
typedef struct {
    Queue admin,io;
    Reg *r;
    u8 *bounce;
    u64 *list;
    u32 stride,maxsec,limit;
    bool failed;
} Controller;
typedef struct {Controller *c;u32 id,unit;} Namespace;
static bool ready(Controller *c,bool want){
    u64 end=millis()+c->limit;
    do{
        u32 status=c->r[7];
        if(status&2)return false;
        if((bool)(status&1)==want)return true;
        relax();
    }while(millis()<end);
    return false;
}
static void prepare(Controller *c,Queue *q,u16 index,u16 count){
    q->count=count;q->phase=1;
    q->sq=alloc(4096,4096);q->cq=alloc(4096,4096);
    q->sq_db=c->r+0x400+index*2*c->stride;q->cq_db=q->sq_db+c->stride;
}
static bool issue(Controller *c,Queue *q,u8 op,u32 nsid,u64 prp,u64 next,u32 a,u32 b,u32 n){
    if(c->failed)return false;
    u32 *p=q->sq+q->tail*16;
    memset(p,0,64);p[0]=op|((u32)++q->id<<16);p[1]=nsid;
    p[6]=prp;p[7]=prp>>32;p[8]=next;p[9]=next>>32;p[10]=a;p[11]=b;p[12]=n;
    q->tail=(q->tail+1)%q->count;
    barrier();*q->sq_db=q->tail;
    u64 end=millis()+max(4000,c->limit);
    Reg *entry=q->cq+q->head*4;
    while(((entry[3]>>16)&1)!=q->phase){
        if(millis()>end || (c->r[7]&2)){c->failed=true;return false;}
        relax();
    }
    barrier();u32 result=entry[3];
    if(++q->head==q->count){q->head=0;q->phase^=1;}
    *q->cq_db=q->head;
    if((result&65535)!=q->id || ((result>>17)&0x7ff)){
        logf_("NVMe error op=%x completion=%x\n",op,result);return false;
    }
    return true;
}
static bool transfer(void *arg,u64 lba,u32 count,void *buf,bool write){
    Namespace *ns=arg;Controller *c=ns->c;u8 *p=buf;
    if(lba%ns->unit||count%ns->unit)return false;
    while(count){
        u32 n=min(count,c->maxsec);
        u64 b=(u64)c->bounce,next=0;
        if(n>16)next=(u64)c->list;
        else if(n>8)next=b+4096;
        if(write)memcpy(c->bounce,p,n*512);
        u64 first=lba/ns->unit;
        if(!issue(c,&c->io,write?1:2,ns->id,b,next,first,first>>32,n/ns->unit-1))return false;
        if(!write)memcpy(p,c->bounce,n*512);
        p+=n*512;lba+=n;count-=n;
    }
    return true;
}
static bool flush(void *arg){
    Namespace *ns=arg;
    return issue(ns->c,&ns->c->io,0,ns->id,0,0,0,0,0);
}
static bool identify(Controller *c,u32 id,u8 cns){
    memset(c->bounce,0,4096);
    return issue(c,&c->admin,6,id,(u64)c->bounce,0,cns,0,0);
}
static void extract(char *dst,const u8 *src,int n){
    while(n&&src[n-1]==' ')n--;
    memcpy(dst,src,n);dst[n]=0;
}
void nvme_detect(Pci *p){
    if(!p->bar[0]||(p->bar[0]&1))return;
    pci_enable(p,false);
    Reg *r=map_mmio(p->bar[0],0x2000);
    if(!r||r[0]==~0u)return;
    u64 cap=r[0]|((u64)r[1]<<32);
    /* Only NVM command set, doorbells within the BAR and 4 KiB pages. */
    if(!(cap&(1ull<<37))||((cap>>48)&15)||((cap>>32)&15)>8)return;
    int n=min((cap&65535)+1,32);if(n<2)return;
    Controller *c=alloc(sizeof *c,16);
    c->r=r;c->stride=1<<((cap>>32)&15);c->limit=500*max(2,(cap>>24)&255);
    r[3]=~0u;
    r[5]&=~1u;
    if(!ready(c,false))return;
    prepare(c,&c->admin,0,n);prepare(c,&c->io,1,n);
    r[9]=(n-1)|((n-1)<<16);
    r[10]=(u64)c->admin.sq;r[11]=(u64)c->admin.sq>>32;
    r[12]=(u64)c->admin.cq;r[13]=(u64)c->admin.cq>>32;
    barrier();r[5]=0x00460001;
    if(!ready(c,true))return;
    c->bounce=alloc(IO_SECTORS*512,4096);c->list=alloc(4096,4096);
    for(int i=1;i<IO_SECTORS/8;i++)c->list[i-1]=(u64)c->bounce+4096*i;
    if(!identify(c,0,1))return;
    Drive d={.transfer=transfer,.flush=flush};
    COPY(d.bus,"NVMe");extract(d.model,c->bounce+24,40);extract(d.serial,c->bounce+4,20);
    u8 mdts=c->bounce[77];c->maxsec=mdts&&mdts<4?(8u<<mdts):IO_SECTORS;
    if(!issue(c,&c->admin,9,0,0,0,7,0,0))return;
    u32 shape=1|((n-1)<<16);
    if(!issue(c,&c->admin,5,0,(u64)c->io.cq,0,shape,1,0)||
       !issue(c,&c->admin,1,0,(u64)c->io.sq,0,shape,0x10001,0))return;
    u32 ids[MAX_DRIVES]={1};
    if(identify(c,0,2))memcpy(ids,c->bounce,sizeof ids);
    for(int i=0;i<MAX_DRIVES&&ids[i]&&drive_count<MAX_DRIVES;i++){
        if(!identify(c,ids[i],0))continue;
        u8 lbaf=c->bounce[26]&15;u8 *lba=c->bounce+128+4*lbaf;
        if((c->bounce[26]&0x60)||lbaf>c->bounce[25]||lba[0]||lba[1]||
           (lba[2]!=9&&lba[2]!=12)||(c->bounce[29]&7))continue;
        u32 unit=1u<<(lba[2]-9);
        memcpy(&d.sectors,c->bounce,8);
        if(!d.sectors||d.sectors>~0ull/unit)continue;
        d.logical_bytes=unit*512;d.sectors*=unit;
        Namespace *ns=alloc(sizeof *ns,16);ns->c=c;ns->id=ids[i];ns->unit=unit;d.ctx=ns;
        drive_add(&d);
    }
}
