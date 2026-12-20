/* EHCI high-speed USB. The periodic schedule polls a fixed QH per HID,
 * while the asynchronous one contains one reclamation head. All data
 * buffers are below 4 GiB and do not cross a 4 KiB boundary. */
#include "usb_classic.h"
typedef volatile u32 Reg;
typedef struct {Reg next,alt,token,buffer[5],high[5],pad[3];} Qtd;
typedef struct {Reg link,ep,caps,current;Qtd transfer;u32 reserved[12];} Queue;
_Static_assert(sizeof(Qtd)==64&&sizeof(Queue)==128,"EHCI DMA layout");
typedef struct {
    Reg *op;
    u32 *frames;
    Queue *periodic,*async;
    Qtd *interrupt,*control;
    bool companion;
} Ehci;
enum { TERMINATE=1,QUEUE=2,RUN=1,RESET=2,PER=1<<4,ASYNC=1<<5,HALTED=1<<12,
       ACTIVE=1<<7,ERROR=0x7c,PSC=42,PORT0=17 };
static bool schedule(ClassicHost *c,u32 which,bool enable){
    Ehci *e=c->state;
    if(enable)e->op[0]|=which;
    else e->op[0]&=~which;
    if(classic_wait(e->op+1,which<<10,enable?which<<10:0,140))return true;
    e->op[0]&=~RUN;c->failed=true;return false;
}
static void idle(Queue *q){
    q->ep=0;q->caps=1u<<30;q->current=0;
    q->transfer.next=q->transfer.alt=TERMINATE;q->transfer.token=0;
}
static bool start(ClassicHost *c,Pci *dev){
    if(!dev->bar[0]||(dev->bar[0]&1))return false;
    Reg *cap=map_mmio(dev->bar[0],4096);if(!cap)return false;
    pci_enable(dev,false);
    if((cap[0]&255)<12||(cap[0]&3)||(cap[0]>>16)==0xffff)return false;
    u32 ports=cap[1]&15;
    if(!ports)return false;
    u32 ext=(cap[2]>>8)&255;
    for(int n=0;ext>=0x40&&ext<=0xf8&&n<36;n++){
        u32 value=pci_read(dev,ext);
        if((value&255)==1){
            pci_write(dev,ext,value|(1u<<24));
            u64 until=millis()+900;
            while(pci_read(dev,ext)&(1u<<16)){if(millis()>=until)return false;relax();}
            pci_write(dev,ext+4,0);
            break;
        }
        ext=(value>>8)&255;
    }
    Ehci *e=c->state=alloc(sizeof *e,16);
    c->ports=ports;e->companion=!!(cap[1]&0xf000);
    Reg *op=e->op=cap+(cap[0]&255)/4;
    op[2]=0;op[0]&=~(PER|ASYNC|RUN);
    if(!classic_wait(op+1,HALTED,HALTED,200))return false;
    op[0]=RESET;
    if(!classic_wait(op,RESET,0,1000))return false;
    op[2]=0;op[1]=0x3f;
    if(cap[2]&1)op[4]=0;
    e->frames=alloc(4096,4096);
    e->periodic=alloc(sizeof(Queue)*CLASSIC_INPUTS,128);
    e->async=alloc(sizeof(Queue),128);
    e->control=alloc(sizeof(Qtd)*3,64);
    e->interrupt=alloc(sizeof(Qtd)*INPUT_PENDING*CLASSIC_INPUTS,64);
    for(int i=0;i<CLASSIC_INPUTS;i++){
        Queue *q=e->periodic+i;
        q->link=i+1<CLASSIC_INPUTS?dma32(q+1)|QUEUE:TERMINATE;
        idle(q);
    }
    for(int i=0;i<1024;i++)e->frames[i]=dma32(e->periodic)|QUEUE;
    idle(e->async);e->async->link=dma32(e->async)|QUEUE;
    e->async->ep=1<<15;
    barrier();op[3]=0;op[5]=dma32(e->frames);op[6]=dma32(e->async);
    op[0]=(8u<<16)|RUN;op[16]=1;
    if(!classic_wait(op+1,HALTED,0,200))return false;
    if(cap[1]&(1<<4))for(unsigned i=0;i<ports;i++)op[PORT0+i]|=1<<12;
    delay_us(30000);
    return schedule(c,PER,true);
}
static bool online(ClassicHost *c,int port,bool *change){
    Ehci *e=c->state;Reg *p=e->op+PORT0+port;
    u32 status=*p;*change=!!(status&2);
    if(status&PSC)*p=status;
    return (status&1)&&!(status&((1<<13)|(1<<4)));
}
static int reset(ClassicHost *c,int port){
    Ehci *e=c->state;Reg *p=e->op+PORT0+port;
    u32 v=*p;
    if(!(v&1))return 0;
    if(e->companion&&(v&0xc00)==0x400){*p=(v&~PSC)|(1<<13);return 0;}
    *p=(v&~(PSC|4))|(1<<8);delay_us(55000);
    *p=*p&~(PSC|(1<<8));
    if(!classic_wait(p,1<<8,0,100))return 0;
    delay_us(12000);
    v=*p;if(v&PSC)*p=v;
    if((v&5)==5)return USB_HIGH;
    if((v&1)&&e->companion)*p=(v&~PSC)|(1<<13);
    return 0;
}
static void descriptor(Qtd *t,int pid,int toggle,void *data,int length,Qtd *next){
    t->next=next?dma32(next):TERMINATE;t->alt=TERMINATE;
    t->buffer[0]=length?dma32(data):0;
    t->token=ACTIVE|((u32)pid<<8)|(3u<<10)|((u32)length<<16)|((u32)toggle<<31);
}
static void endpoint(Queue *q,const UsbPipe *p,bool interrupt,int slot){
    u32 speed=p->speed==USB_HIGH?2:p->speed==USB_LOW?1:0;
    q->ep=p->address|((u32)p->ep<<8)|(speed<<12)|(1u<<14)|((u32)p->packet<<16);
    if(!interrupt){
        q->ep|=(1u<<15)|(4u<<28);
        if(!p->ep&&speed!=2)q->ep|=1u<<27;
    }
    q->caps=(1u<<30)|((u32)p->hub<<16)|((u32)p->port<<23);
    if(interrupt){
        if(speed==2){
            unsigned stride=1u<<(clamp(p->interval,1,4)-1);
            for(unsigned j=slot%stride;j<8;j+=stride)q->caps|=1u<<j;
        }else q->caps|=0x1c01;
    }
}
static void publish(Queue *q,Qtd *first){
    q->current=0;
    q->transfer.alt=TERMINATE;
    q->transfer.token=0;
    barrier();q->transfer.next=dma32(first);barrier();
}
static int transfer(ClassicHost *c,UsbPipe *pipe,UsbRequest *req,bool read,void *buf,int len){
    Ehci *e=c->state;
    if(c->failed||len<0||len>4096||!pipe->packet||(!req&&!len)||
       (pipe->speed!=USB_HIGH&&!pipe->hub))return -1;
    Queue *q=e->async;Qtd *t=e->control;
    int n=0,body=-1;
    if(req){descriptor(t,2,0,req,8,t+1);n++;}
    if(len){
        body=n;
        descriptor(t+n,read?1:0,req?1:pipe->toggle,buf,len,req?t+n+1:NULL);
        if(req)t[n].alt=dma32(t+n+1);
        n++;
    }
    if(req)descriptor(t+n++,read?0:1,1,NULL,0,NULL);
    endpoint(q,pipe,false,0);publish(q,t);
    e->op[6]=dma32(q);
    if(!schedule(c,ASYNC,true))return -1;
    u64 until=millis()+1400;
    while((t[n-1].token&ACTIVE)&&!(q->transfer.token&0x40)&&
          !(e->op[1]&0x10)&&millis()<until)relax();
    if(!schedule(c,ASYNC,false))return -1;
    barrier();
    for(int i=0;i<n;i++)if(t[i].token&(ACTIVE|ERROR)){
        logf_("EHCI transfer stopped part=%d token=%x status=%x\n",i,t[i].token,e->op[1]);
        return -1;
    }
    int count=body<0?0:len-(int)((t[body].token>>16)&0x7fff);
    if(!req&&count>=0)pipe->toggle^=(max(count,1)+pipe->packet-1)/pipe->packet&1;
    return count;
}
static void stop(ClassicHost *c,int index){
    Ehci *e=c->state;
    if(c->failed||!schedule(c,PER,false))return;
    idle(e->periodic+index);barrier();
    schedule(c,PER,true);
}
static void attach(ClassicHost *c){
    Ehci *e=c->state;
    UsbSchedule s;
    u32 links[CLASSIC_INPUTS];
    for(int i=0;i<CLASSIC_INPUTS;i++)links[i]=dma32(e->periodic+i)|QUEUE;
    classic_schedule(&s,c,links,TERMINATE);
    if(!schedule(c,PER,false))return;
    for(int i=0;i<CLASSIC_INPUTS;i++){
        Queue *q=e->periodic+i;
        q->link=s.next[i];
        if(!q->ep&&c->input[i].device)endpoint(q,&c->input[i].pipe,true,i);
    }
    for(int i=0;i<1024;i++)e->frames[i]=s.frame[i%INPUT_FRAMES];
    barrier();schedule(c,PER,true);
}
static void arm(ClassicHost *c,int index){
    Ehci *e=c->state;Listener *l=c->input+index;
    Qtd *t=e->interrupt+index*INPUT_PENDING;
    for(unsigned k=0;k<l->count;k++){
        Qtd *next=k+1<l->count?t+k+1:NULL;
        descriptor(t+k,1,l->pipe.toggle^(k&1),report_buffer(l,k),l->pipe.packet,next);
        /* Short HID reports still advance to the next interrupt IN. */
        t[k].alt=t[k].next;
    }
    publish(e->periodic+index,t);
}
static int poll(ClassicHost *c,int index){
    Ehci *e=c->state;UsbPipe *p=&c->input[index].pipe;
    u32 token=e->interrupt[index*INPUT_PENDING+c->input[index].next].token;
    if(token&ACTIVE)return USB_PENDING;
    if(token&ERROR)return USB_STOPPED;
    barrier();
    int len=p->packet-(int)((token>>16)&0x7fff);
    if(len<0)return USB_STOPPED;
    p->toggle^=1;return len;
}
const HostOps ehci_ops={"EHCI",start,online,reset,transfer,attach,arm,poll,stop};
