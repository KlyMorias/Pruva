/* Open Host Controller Interface, 1.0/1.1. The HCCA and endpoint lists
 * remain stable for the lifetime of the controller. Each schedule has a
 * dummy TD at its tail. Polling the ED head avoids racing the done list. */
#include "usb_classic.h"
typedef volatile u32 Reg;
typedef struct {Reg info,tail,head,next;} Ed;
typedef struct {Reg flags,ptr,next,last;} Td;
typedef struct {
    Reg *reg;
    Ed *ed;
    Td *td,*intr;
    Reg *hcca;
} Ohci;
enum { SKIP=1<<14, PER=1<<2, CTRL=1<<4, BULK=1<<5, RUN=2<<6,
       CONTROL_ED=CLASSIC_INPUTS,BULK_ED=CLASSIC_INPUTS+1,TD_COUNT=515 };
enum { HC_CTRL=1,CMD=2,IRQ=3,IRQ_OFF=5,HCCA=6,C_HEAD=8,B_HEAD=10,
       FRAME=13,PERIOD=16,LS_THRESHOLD=17,RH_A=18,RH_STATUS=20,PORT0=21 };

static bool start(ClassicHost *c,Pci *dev){
    if(!dev->bar[0]||(dev->bar[0]&1))return false;
    Reg *r=map_mmio(dev->bar[0],4096);
    if(!r)return false;
    pci_enable(dev,false);
    if((r[0]&255)!=0x10&&(r[0]&255)!=0x11)return false;
    if(r[HC_CTRL]&(1<<8)){
        r[CMD]=8;
        if(!classic_wait(r+HC_CTRL,1<<8,0,600))return false;
    }
    r[IRQ_OFF]=0xffffffff;
    u32 fi=r[FRAME]&0x3fff;
    if(fi<11800||fi>12100)fi=11999;
    r[HC_CTRL]=0;delay_us(15000);
    r[CMD]=1;
    if(!classic_wait(r+CMD,1,0,120))return false;
    Ohci *o=c->state=alloc(sizeof *o,16);
    o->reg=r;
    o->hcca=alloc(256,256);
    o->ed=alloc((CLASSIC_INPUTS+2)*sizeof(Ed),16);
    o->td=alloc(TD_COUNT*sizeof(Td),16);
    o->intr=alloc((INPUT_PENDING+1)*CLASSIC_INPUTS*sizeof(Td),16);
    for(int i=0;i<=BULK_ED;i++){
        o->ed[i].info=SKIP;
        if(i<CLASSIC_INPUTS-1)o->ed[i].next=dma32(o->ed+i+1);
    }
    for(int i=0;i<32;i++)o->hcca[i]=dma32(o->ed);
    barrier();
    r[IRQ_OFF]=0xffffffff;r[IRQ]=0x7fffffff;
    r[HCCA]=dma32(o->hcca);
    r[C_HEAD]=dma32(o->ed+CONTROL_ED);r[B_HEAD]=dma32(o->ed+BULK_ED);
    r[FRAME]=fi|(((fi-210)*6/7)<<16)|((~r[FRAME])&0x80000000u);
    r[PERIOD]=fi*9/10;r[LS_THRESHOLD]=0x628;
    r[HC_CTRL]=RUN|PER|CTRL|BULK|1;
    u32 descriptor=r[RH_A];c->ports=descriptor&255;
    if(c->ports<1||c->ports>CLASSIC_PORTS)return false;
    r[RH_STATUS]=1u<<16;
    for(int i=0;i<c->ports;i++)r[PORT0+i]=1<<8;
    delay_us(max(25,(descriptor>>24)*2+5)*1000);
    return (r[HC_CTRL]&0xc0)==RUN&&!(r[IRQ]&16);
}
static bool online(ClassicHost *c,int port,bool *change){
    Ohci *o=c->state;
    Reg *p=o->reg+PORT0+port;
    u32 v=*p;
    *change=!!(v&(1u<<16));
    if(v&0x1f0000)*p=v&0x1f0000;
    return (v&1)&&!(v&8);
}
static int reset(ClassicHost *c,int port){
    Ohci *o=c->state;Reg *p=o->reg+PORT0+port;
    *p=1<<4;delay_us(12000);
    if(!classic_wait(p,(1<<4)|3,3,200))return 0;
    u32 status=*p;*p=status&0x1f0000;
    delay_us(10000);
    return status&(1<<9)?USB_LOW:USB_FULL;
}
static void skip(Ed *e){
    e->info|=SKIP;barrier();delay_us(2400);
    e->head=e->tail=0;barrier();
}
static void stop(ClassicHost *c,int index){
    Ohci *o=c->state;
    skip(o->ed+index);
}
static void set_td(Td *t,int pid,int toggle,void *buf,int count,bool short_ok){
    t->flags=0xf0000000u|(7u<<21)|((u32)(toggle+2)<<24)|((u32)pid<<19)|(short_ok?1u<<18:0);
    t->ptr=count?dma32(buf):0;
    t->last=count?dma32(buf)+count-1:0;
    t->next=dma32(t+1);
}
static void publish(Ed *e,const UsbPipe *p,Td *td,int count){
    e->info=SKIP;
    /* Complete the done-head writeback at the next frame, even though
     * interrupts are masked. Otherwise the HC may retain retired TDs. */
    td[count-1].flags&=~(7u<<21);
    e->tail=dma32(td+count);e->head=dma32(td);
    barrier();
    e->info=p->address|((u32)p->ep<<7)|(p->speed==USB_LOW?1u<<13:0)|((u32)p->packet<<16);
    barrier();
}
static void acknowledge(Ohci *o){
    if(o->reg[IRQ]&2){o->hcca[33]=0;barrier();o->reg[IRQ]=2;}
}
static int schedule(ClassicHost *c,UsbPipe *pipe,UsbRequest *req,bool read,void *buf,int len){
    Ohci *o=c->state;
    if(len<0||len>4096||pipe->packet<8||pipe->packet>64||pipe->speed==USB_HIGH)return -1;
    Ed *e=o->ed+(req?CONTROL_ED:BULK_ED);Td *t=o->td;
    int n=0,toggle=req?1:pipe->toggle;
    if(req)set_td(t+n++,0,0,req,8,false);
    for(int at=0;at<len;at+=pipe->packet){
        set_td(t+n++,read?2:1,toggle,(u8*)buf+at,min(pipe->packet,len-at),false);
        toggle^=1;
    }
    if(req)set_td(t+n++,read?1:2,1,NULL,0,false);
    if(!n)return 0;
    acknowledge(o);
    publish(e,pipe,t,n);
    o->reg[CMD]=req?2:4;
    u64 end=millis()+1250;
    while((e->head&~15u)!=e->tail&&!(e->head&1)&&!(o->reg[IRQ]&16)&&millis()<end)relax();
    barrier();
    if((e->head&~15u)!=e->tail||(e->head&1)){
        logf_("OHCI transfer failed head=%x tail=%x cc=%u status=%x\n",
              e->head,e->tail,t[0].flags>>28,o->reg[IRQ]);
        if(o->reg[IRQ]&16)c->failed=true;
        skip(e);return -1;
    }
    e->info=SKIP;
    for(int i=0;i<n;i++)if((t[i].flags>>28)||t[i].ptr)return -1;
    if(!req)pipe->toggle=toggle;
    return len;
}
/* A full-speed bus fits only a limited number of 64-byte packets per
 * frame. Do not post long uninterruptible bulk chains to the controller. */
static int transfer(ClassicHost *c,UsbPipe *pipe,UsbRequest *req,bool read,void *buf,int len){
    if(req)return schedule(c,pipe,req,read,buf,len);
    int done=0;
    while(done<len){
        int n=min(len-done,pipe->packet*12);
        if(n<=0||schedule(c,pipe,NULL,read,(u8*)buf+done,n)!=n)return -1;
        done+=n;
    }
    return done;
}
static void attach(ClassicHost *c){
    Ohci *o=c->state;
    UsbSchedule s;
    u32 links[CLASSIC_INPUTS];
    for(int i=0;i<CLASSIC_INPUTS;i++)links[i]=dma32(o->ed+i);
    classic_schedule(&s,c,links,0);
    o->reg[HC_CTRL]&=~PER;
    barrier();delay_us(2400);
    for(int i=0;i<CLASSIC_INPUTS;i++)o->ed[i].next=s.next[i];
    for(int i=0;i<INPUT_FRAMES;i++)o->hcca[i]=s.frame[i];
    barrier();o->reg[HC_CTRL]|=PER;
}
static void arm(ClassicHost *c,int index){
    Ohci *o=c->state;Listener *l=c->input+index;
    Td *t=o->intr+index*(INPUT_PENDING+1);
    acknowledge(o);
    for(unsigned k=0;k<l->count;k++)
        set_td(t+k,2,l->pipe.toggle^(k&1),report_buffer(l,k),l->pipe.packet,true);
    publish(o->ed+index,&l->pipe,t,l->count);
}
static int poll(ClassicHost *c,int index){
    Ohci *o=c->state;Listener *l=c->input+index;
    Ed *e=o->ed+index;
    Td *t=o->intr+index*(INPUT_PENDING+1)+l->next;
    u32 head=e->head;
    if(head&1)return USB_STOPPED;
    if((head&~15u)==dma32(t))return USB_PENDING;
    barrier();
    if(t->flags>>28)return USB_STOPPED;
    if(l->next+1==l->count){
        if((head&~15u)!=e->tail)return USB_STOPPED;
        e->info=SKIP;
    }
    u32 actual=t->ptr?t->ptr-dma32(report_buffer(l,l->next)):l->pipe.packet;
    if(actual>l->pipe.packet)return USB_STOPPED;
    l->pipe.toggle^=1;
    return actual;
}
const HostOps ohci_ops={"OHCI",start,online,reset,transfer,attach,arm,poll,stop};
