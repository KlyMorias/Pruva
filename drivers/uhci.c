/* UHCI 1.1 frame list. Each interrupt input owns a batch of IN TDs.
 * The final queue is for serialized control and bulk requests and runs
 * every frame, independently of the periodic input schedule. */
#include "usb_classic.h"
enum { TERM=1,QH_LINK=2,DEPTH=4,ACTIVE=1<<23,LOW_SPEED=1<<26,RETRY=3<<27,
       ERROR=0x00760000,PID_SETUP=0x2d,PID_IN=0x69,PID_OUT=0xe1,MAX_TD=514 };
typedef struct {volatile u32 link,status,token,buffer;} Td;
typedef struct {volatile u32 next,element;u32 reserved[2];} Head;
typedef struct {
    u16 io;
    Head *qh;
    u32 *frames;
    Td *sync,*interrupt;
} Uhci;

static bool start(ClassicHost *c,Pci *p){
    if(!(p->bar[4]&1)||p->bar[4]>0xffdf)return false;
    Uhci *u=c->state=alloc(sizeof *u,16);
    u16 io=u->io=p->bar[4]&~1u;
    pci_enable(p,true);
    /* Disable firmware keyboard/mouse emulation on the Intel interface. */
    if(p->vendor==0x8086)pci_write(p,0xc0,(pci_read(p,0xc0)&0xffff0000u)|0x8f00);
    out16(io+4,0);out16(io,0);delay_us(2000);
    out16(io,2);
    u64 deadline=millis()+120;
    while(in16(io)&2){if(millis()>=deadline)return false;relax();}
    out16(io+4,0);out16(io+2,0x3f);
    u32 *frames=u->frames=alloc(4096,4096);
    u->qh=alloc((CLASSIC_INPUTS+1)*sizeof(Head),16);
    u->interrupt=alloc(INPUT_PENDING*CLASSIC_INPUTS*sizeof(Td),16);
    u->sync=alloc(MAX_TD*sizeof(Td),16);
    for(int i=0;i<=CLASSIC_INPUTS;i++){
        u->qh[i].next=i==CLASSIC_INPUTS?TERM:dma32(u->qh+i+1)|QH_LINK;
        u->qh[i].element=TERM;
    }
    for(int i=0;i<1024;i++)frames[i]=dma32(u->qh)|QH_LINK;
    barrier();
    out16(io+6,0);out32(io+8,dma32(frames));out8(io+12,0x40);
    out16(io,0xc1);delay_us(3000);
    if(in16(io+2)&0x38)return false;
    c->ports=2;return true;
}
static bool online(ClassicHost *c,int port,bool *change){
    Uhci *u=c->state;
    u16 reg=u->io+0x10+2*port,value=in16(reg);
    *change=!!(value&2);
    if(value&10)out16(reg,(value&0x1204)|(value&10));
    return value!=0xffff&&(value&1);
}
static int reset(ClassicHost *c,int port){
    Uhci *u=c->state;
    u16 reg=u->io+0x10+port*2;
    out16(reg,1<<9);delay_us(55000);
    out16(reg,0);delay_us(12000);
    for(int i=0;i<6;i++){
        u16 ps=in16(reg);
        if(!(ps&1))return 0;
        out16(reg,(ps&10)|4);delay_us(3000);
        ps=in16(reg);
        if((ps&5)==5){
            if(ps&10)out16(reg,(ps&10)|4);
            return ps&0x100?USB_LOW:USB_FULL;
        }
    }
    return 0;
}
static void td_set(Td *t,UsbPipe *p,int pid,u32 toggle,void *data,int length){
    t->link=TERM;
    t->buffer=length?dma32(data):0;
    t->token=(u32)pid|((u32)p->address<<8)|((u32)p->ep<<15)|
        (toggle<<19)|(((u32)(length-1)&0x7ff)<<21);
    t->status=0x7ff|ACTIVE|RETRY|(p->speed==USB_LOW?LOW_SPEED:0);
}
static void stop(ClassicHost *c,int index){
    Uhci *u=c->state;
    Head *q=u->qh+index;
    q->element=TERM;barrier();delay_us(2200);
    q->element=TERM;barrier();
}
static bool sync_wait(ClassicHost *c,int n){
    Uhci *u=c->state;Head *q=u->qh+CLASSIC_INPUTS;
    barrier();q->element=dma32(u->sync);barrier();
    u64 deadline=millis()+1100;
    int current=0;
    for(;;){
        while(current<n&&!(u->sync[current].status&ACTIVE)){
            if(u->sync[current].status&ERROR)goto fail;
            current++;
        }
        if(current==n&&(q->element&1)){barrier();return true;}
        if(millis()>=deadline)break;
        relax();
    }
fail:
    logf_("UHCI transfer failed at %d/%d flags=%x\n",current,n,u->sync[min(current,n-1)].status);
    stop(c,CLASSIC_INPUTS);return false;
}
static int transfer(ClassicHost *c,UsbPipe *pipe,UsbRequest *req,bool read,void *buf,int len){
    Uhci *u=c->state;Td *t=u->sync;
    if(len<0||len>4096||pipe->packet<8||pipe->packet>64||pipe->speed==USB_HIGH)return -1;
    int n=0,toggle=req?1:pipe->toggle;
    if(req)td_set(t+n++,pipe,PID_SETUP,0,req,8);
    for(int at=0;at<len;at+=pipe->packet){
        td_set(t+n++,pipe,read?PID_IN:PID_OUT,toggle,(u8*)buf+at,min(pipe->packet,len-at));
        toggle^=1;
    }
    if(req)td_set(t+n++,pipe,read?PID_OUT:PID_IN,1,NULL,0);
    if(!n)return 0;
    for(int i=0;i<n-1;i++)t[i].link=dma32(t+i+1)|DEPTH;
    if(!sync_wait(c,n))return -1;
    int count=0;
    for(int i=req?1:0;i<n-(req?1:0);i++){
        u32 bytes=((t[i].status&0x7ff)+1)&0x7ff;
        if(bytes>pipe->packet)return -1;
        count+=(int)bytes;
    }
    if(!req)pipe->toggle=toggle;
    return count<=len?count:-1;
}
static void attach(ClassicHost *c){
    Uhci *u=c->state;
    UsbSchedule s;
    u32 links[CLASSIC_INPUTS];
    for(int i=0;i<CLASSIC_INPUTS;i++)links[i]=dma32(u->qh+i)|QH_LINK;
    classic_schedule(&s,c,links,dma32(u->qh+CLASSIC_INPUTS)|QH_LINK);
    /* Rebuild the tree only at enumeration, with the HC halted. */
    u16 cmd=in16(u->io);
    out16(u->io,cmd&~1u);
    u64 until=millis()+100;
    while(!(in16(u->io+2)&0x20)){
        if(millis()>=until){c->failed=true;return;}
        relax();
    }
    for(int i=0;i<CLASSIC_INPUTS;i++)u->qh[i].next=s.next[i];
    for(int i=0;i<1024;i++)u->frames[i]=s.frame[i%INPUT_FRAMES];
    barrier();out16(u->io,cmd);
}
static void arm(ClassicHost *c,int i){
    Uhci *u=c->state;Listener *l=c->input+i;
    Td *t=u->interrupt+i*INPUT_PENDING;
    for(unsigned k=0;k<l->count;k++){
        td_set(t+k,&l->pipe,PID_IN,l->pipe.toggle^(k&1),report_buffer(l,k),l->pipe.packet);
        /* Breadth first: one packet per visit, then the next queue. */
        if(k+1<l->count)t[k].link=dma32(t+k+1);
    }
    barrier();u->qh[i].element=dma32(t);barrier();
}
static int poll(ClassicHost *c,int i){
    Uhci *u=c->state;
    Listener *l=c->input+i;
    Td *t=u->interrupt+i*INPUT_PENDING+l->next;
    u32 status=t->status;
    if(status&ACTIVE)return USB_PENDING;
    if(status&ERROR)return USB_STOPPED;
    u32 current=u->qh[i].element;
    if((current&~15u)==dma32(t)||(l->next+1==l->count&&!(current&1)))return USB_PENDING;
    barrier();
    UsbPipe *p=&c->input[i].pipe;
    int n=((status&0x7ff)+1)&0x7ff;
    if(n>p->packet)return USB_STOPPED;
    p->toggle^=1;
    return n;
}
const HostOps uhci_ops={"UHCI",start,online,reset,transfer,attach,arm,poll,stop};
