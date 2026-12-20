/* Pruva xHCI host controller and USB HID driver. The firmware is no longer
 * running when this code starts. USB mass storage is always read-only. */
#include "usb_device.h"
#include "usb_classic.h"
#include "input.h"
#include "platform.h"
#include "pci.h"
#include "io.h"

enum { MAX_XHCI=4, MAX_SLOTS=24, MAX_HID=16, RING_N=256, STATUS_ERROR=0xff,
       EVENT_N=1024, HID_PENDING=32, REPORT_STRIDE=1024 };
_Static_assert(MAX_HID*HID_PENDING<=EVENT_N/2,"reserve events for control, ports and storage");
typedef volatile u32 R;
typedef struct {u64 ptr;u32 size,flags;} Trb;
typedef struct {Trb *entries;int at;u32 cycle;} Ring;
typedef struct Controller Controller;
typedef struct {
    Controller *c;u32 slot,speed,port;
    Ring ctrl;
    u8 *out,*in,*buf;
    int mps;
    u32 route,tt,changes;
    int depth,ports,tt_time,power_delay;
    u8 child[16],poll_port;
    bool switchable,rearm;
    u64 last_poll,due[16];
} UsbDevice;
typedef struct {
    UsbDevice *device;
    Ring ring;
    int kind,ep,len;
    bool live;
    u8 *report;
    Trb *posted[HID_PENDING];
    unsigned next,depth;
    UsbInput input;
} Hid;
struct Controller {
    R *op,*db,*intr;
    u64 *dcbaa;
    Ring cmd,ev;
    u32 slots,ports,ctx;
    bool failed;
    u64 last_probe;
    u8 port_slots[256];
    u64 debounce[256];
    UsbDevice devices[MAX_SLOTS+1];
};
static Controller controllers[MAX_XHCI];
static int nctrl;
static Hid hid[MAX_HID];
#define TYPE(t) ((u32)(t)<<10)
static void write64(R *r,u64 value){r[0]=value;r[1]=value>>32;}
static bool wait_state(R *p,u32 mask,u32 v,u32 ms){
    u64 end=millis()+ms;
    do{if((*p&mask)==v)return true;relax();}while(millis()<end);
    return false;
}
static void ring_init(Ring *r){
    if(!r->entries)r->entries=alloc(4096,4096);
    else memset(r->entries,0,4096);
    r->at=0;r->cycle=1;
}
static void put(Trb *t,u64 ptr,u32 n,u32 ctrl,u32 cycle){
    volatile Trb *p=t;p->ptr=ptr;p->size=n;barrier();p->flags=ctrl|cycle;
}
static Trb *produce(Ring *r,u64 ptr,u32 n,u32 ctrl){
    Trb *t=r->entries+r->at++;
    put(t,ptr,n,ctrl,r->cycle);
    if(r->at==RING_N-1){
        put(r->entries+r->at,(u64)r->entries,0,TYPE(6)|2,r->cycle);
        r->at=0;r->cycle^=1;
    }
    return t;
}
static bool event(Controller *c,Trb *out){
    Ring *r=&c->ev;
    volatile Trb *p=r->entries+r->at;
    if((p->flags&1)!=r->cycle)return false;
    barrier();*out=*p;
    if(++r->at==EVENT_N){r->at=0;r->cycle^=1;}
    write64(c->intr+6,(u64)(r->entries+r->at)|8);
    return true;
}
/* Keep several interrupt IN transactions live while the compositor,
 * a filesystem flush or an unrelated device occupies the main loop.
 * A TRB slot wraps after 255 entries, independently of the report FIFO.
 * Never reuse a report until its matching transfer event has arrived. */
static void post_report(Hid *h,unsigned index){
    u8 *data=h->report+index*REPORT_STRIDE;
    memset(data,0,h->len);
    h->posted[index]=produce(&h->ring,(u64)data,h->len,TYPE(1)|(1u<<5)|4);
}
static void notify_endpoint(Hid *h){
    barrier();h->device->c->db[h->device->slot]=h->ep;
}
static void arm(Hid *h){
    /* Hub notifications stay single-shot until the change bits clear. */
    h->depth=h->kind==4?1:HID_PENDING;
    h->next=0;
    for(unsigned k=0;k<h->depth;k++)post_report(h,k);
    notify_endpoint(h);
}
static void release_hid(Hid *h){
    if(!h->live)return;
    usb_input_close(&h->input);h->live=false;
}
static void process_hid(Controller *c,Trb e){
    int slot=e.flags>>24,ep=(e.flags>>16)&31,code=e.size>>24;
    for(int i=0;i<MAX_HID;i++){
        Hid *h=hid+i;
        if(!h->live||h->device->c!=c||(int)h->device->slot!=slot||ep!=h->ep)continue;
        if(code!=1&&code!=13){logf_("xHCI interrupt endpoint stopped code=%d\n",code);release_hid(h);return;}
        unsigned index=h->next;
        int n=h->len-(e.size&0xffffff);
        if(n<0||(e.flags&4)||e.ptr!=(u64)h->posted[index]){
            logf_("xHCI interrupt completion mismatch slot=%d ep=%d\n",slot,ep);
            release_hid(h);return;
        }
        u8 *p=h->report+index*REPORT_STRIDE;
        if(h->kind==4){
            h->device->changes|=(n>=1?p[0]:0)|(n>=2?(u32)p[1]<<8:0);
            h->device->rearm=true;
            break;
        }
        usb_input_report(&h->input,p,n);
        h->next=(index+1)%h->depth;
        post_report(h,index);notify_endpoint(h);
        break;
    }
}
static u32 wait_event(Controller *c,int type,u64 ptr,int slot,Trb *report){
    u64 end=millis()+650;
    do{
        Trb e;
        if(!event(c,&e)){relax();continue;}
        int t=(e.flags>>10)&63;
        if(t==type&&((type==33&&e.ptr==ptr)||(type==32&&(int)(e.flags>>24)==slot&&((e.flags>>16)&31)==1))){
            *report=e;return e.size>>24;
        }
        if(t==32)process_hid(c,e);
    }while(millis()<end);
    return STATUS_ERROR;
}
static int command(Controller *c,int op,int slot,u64 ptr,u32 flags){
    if(c->failed)return 0;
    Trb *t=produce(&c->cmd,ptr,0,TYPE(op)|((u32)slot<<24)|flags);
    barrier();c->db[0]=0;
    Trb e;
    u32 result=wait_event(c,33,(u64)t,0,&e);
    if(result!=1){
        if(result==STATUS_ERROR)c->failed=true;
        logf_("xHCI command %d slot=%d error=%u\n",op,slot,result);return 0;
    }
    return op==9?(int)(e.flags>>24):1;
}
static bool control(UsbDevice *d,u8 type,u8 req,u16 value,u16 index,u16 length){
    u64 setup=type|((u64)req<<8)|((u64)value<<16)|((u64)index<<32)|((u64)length<<48);
    if(length>4096||d->c->failed)return false;
    bool input=length&&(type&128);
    if(input)memset(d->buf,0,length);
    produce(&d->ctrl,setup,8,TYPE(2)|64|(length?(input?3u:2u)<<16:0));
    if(length)produce(&d->ctrl,(u64)d->buf,length,TYPE(3)|(input?1u<<16:0));
    produce(&d->ctrl,0,0,TYPE(4)|(input?0:1u<<16)|(1u<<5));
    barrier();d->c->db[d->slot]=1;
    Trb e;u32 code=wait_event(d->c,32,0,d->slot,&e);
    if(code!=1&&code!=13){
        logf_("xHCI control slot=%u req=%u value=%x code=%u\n",d->slot,req,value,code);return false;
    }
    return true;
}
static u32 *input(UsbDevice *d,u32 index){return (u32*)(d->in+index*d->c->ctx);}
static void ep_context(u32 *ctx,Ring *ring,int type,int interval,int mps,int average){
    u64 ring_addr=(u64)ring->entries;
    ctx[0]=(u32)interval<<16;
    ctx[1]=(u32)mps<<16|(u32)type<<3|6;
    ctx[2]=(u32)ring_addr|1;ctx[3]=ring_addr>>32;
    ctx[4]=average|(type==7?mps<<16:0);
}
static bool address(UsbDevice *d){
    Controller *c=d->c;
    u32 *flags=input(d,0),*slot=input(d,1);
    flags[1]=3;slot[0]=(1u<<27)|(d->speed<<20)|d->route;slot[1]=d->port<<16;slot[2]=d->tt;
    d->mps=d->speed==3?64:d->speed>=4?512:8;
    ep_context(input(d,2),&d->ctrl,4,0,d->mps,8);
    if(!command(c,11,d->slot,(u64)d->in,0))return false;
    delay_us(4000);
    if(!control(d,0x80,6,0x100,0,8))return false;
    if(d->speed==1&&d->buf[7]!=d->mps){
        d->mps=d->buf[7];
        if(d->mps!=16&&d->mps!=32&&d->mps!=64)return false;
        memset(d->in,0,33*c->ctx);flags[1]=2;
        memcpy(input(d,2),d->out+c->ctx,c->ctx);
        input(d,2)[1]=(input(d,2)[1]&0xffff)|((u32)d->mps<<16);
        if(!command(c,13,d->slot,(u64)d->in,0))return false;
    }
    return control(d,0x80,6,0x100,0,18);
}
static int interval_for(u32 speed,int period){
    if(speed>=3)return clamp(period-1,0,15);
    int shift=3;while(period>1){shift++;period>>=1;}
    return min(shift,10);
}
static int parse_interfaces(UsbDevice *d,Interface out[4],bool tablet){
    if(!control(d,0x80,6,0x200,0,9))return 0;
    int total=d->buf[2]|d->buf[3]<<8;
    if(total<9||total>4096||!control(d,0x80,6,0x200,0,total))return 0;
    return usb_interfaces(d->buf,total,d->speed,out,tablet);
}
/* SCSI transparent, bulk-only transport. The only OUT transfers are SCSI
 * command block wrappers. The command list is restricted again here,
 * independently of the read-only Drive implementation in scsi.c. */
typedef struct {
    UsbDevice *device;
    Ring rx,tx;
    int in,out;
    UsbBot bot;
} Bulk;
static Bulk media[USB_DISKS];
static int bulk_io(void *context,bool read,void *buffer,int bytes);

static bool configure_bulk(UsbDevice *d){
    u8 *b=d->buf;
    int total=b[2]|b[3]<<8;
    int rx,tx,rsize,tsize;
    if(!usb_bot_pipes(b,total,&rx,&tx,&rsize,&tsize))return false;
    rx=rx*2+1;tx=tx*2;
    Bulk *port=NULL;
    for(int i=0;i<USB_DISKS;i++)if(!media[i].device){port=media+i;break;}
    if(!port)return false;
    int config=b[5];
    port->device=d;port->in=rx;port->out=tx;
    ring_init(&port->rx);ring_init(&port->tx);
    Controller *c=d->c;
    memset(d->in,0,33*c->ctx);
    u32 *flags=input(d,0),*slot=input(d,1);
    memcpy(slot,d->out,c->ctx);slot[3]=0;
    flags[1]=1|(1u<<rx)|(1u<<tx);
    slot[0]=(slot[0]&0x7ffffff)|((u32)max(rx,tx)<<27);
    ep_context(input(d,rx+1),&port->rx,6,0,rsize,1024);
    ep_context(input(d,tx+1),&port->tx,2,0,tsize,1024);
    if(!command(c,12,d->slot,(u64)d->in,0)||!control(d,0,9,config,0,0))return false;
    usb_bot_start(&port->bot,port,bulk_io);
    logf_("USB storage slot=%u, read-only\n",d->slot);
    return true;
}
static int bulk_io(void *context,bool read,void *buffer,int bytes){
    Bulk *port=context;
    UsbDevice *d=port->device;
    Controller *c=d->c;
    int ep=read?port->in:port->out;
    Trb *sent=produce(read?&port->rx:&port->tx,(u64)buffer,bytes,TYPE(1)|(1u<<5)|4);
    barrier();c->db[d->slot]=ep;
    u64 until=millis()+1250;
    while(millis()<until){
        Trb e;if(!event(c,&e)){relax();continue;}
        if(((e.flags>>10)&63)!=32)continue;
        if((e.flags>>24)==d->slot&&((e.flags>>16)&31)==(u32)ep&&e.ptr==(u64)sent){
            u32 code=e.size>>24,remaining=e.size&0xffffff;
            if((code==1||code==13)&&remaining<=(u32)bytes)return bytes-(int)remaining;
            break;
        }
        process_hid(c,e);
    }
    logf_("USB storage transfer failed, remove and reconnect\n");
    usb_bot_stop(&port->bot);
    return -1;
}
void *usb_bulk_port(int i){
    return i>=0&&i<USB_DISKS&&media[i].bot.ready?&media[i].bot:NULL;
}
/* A USB 2.0 hub exposes a status-change interrupt bitmap plus class
 * requests on endpoint zero. A full-speed subtree can share the nearest
 * high-speed hub's transaction translator. */
static bool hub_feature(UsbDevice *hub,u32 port,u32 selector,bool set){
    return control(hub,0x23,set?3:1,selector,port,0);
}
static bool hub_description(UsbDevice *d){
    if(d->depth>=5||d->speed>3||!control(d,0xa0,6,0x2900,0,7))return false;
    if(d->buf[1]!=0x29||d->buf[0]<7||!d->buf[2]||d->buf[2]>15)return false;
    d->ports=d->buf[2];d->tt_time=d->buf[3]>>5&3;
    d->power_delay=d->buf[5]*2+25;
    d->switchable=(d->buf[3]&3)<2;
    return true;
}
static bool hub_power(UsbDevice *hub){
    if(hub->switchable)for(int i=1;i<=hub->ports;i++){
        if(!hub_feature(hub,i,8,true))return false;
    }
    delay_us(hub->power_delay*1000);
    hub->changes=(1u<<(1+hub->ports))-2;
    hub->last_poll=millis()+2000;
    logf_("USB hub slot=%u ports=%u depth=%u route=%x\n",hub->slot,hub->ports,hub->depth,hub->route);
    return true;
}
static bool configure(UsbDevice *d) {
    u16 vid=d->buf[8]|d->buf[9]<<8,pid=d->buf[10]|d->buf[11]<<8;
    logf_("USB port=%u speed=%u device=%04x:%04x\n",d->port,d->speed,vid,pid);
    Interface it[4];
    /* Keep the original QEMU layout as a fallback for old hypervisors. */
    int n=parse_interfaces(d,it,vid==0x0627&&pid==0x0001);
    if(!n)return configure_bulk(d);
    int config=d->buf[5];Controller *c=d->c;
    bool is_hub=it[0].kind==4;
    if(is_hub&&(n!=1||!hub_description(d)))return false;
    memset(d->in,0,33*c->ctx);
    u32 *flags=input(d,0),*slot=input(d,1);
    memcpy(slot,d->out,c->ctx);slot[3]=0;
    if(is_hub){
        slot[0]|=1u<<26;slot[1]|=(u32)d->ports<<24;
        if(d->speed==3)slot[2]|=(u32)d->tt_time<<16;
    }
    flags[1]=1;int highest=1;
    int added=0;
    for(int i=0;i<n;i++){
        int ep=it[i].addr*2+1;
        if(flags[1]&(1u<<ep))continue;
        flags[1]|=1u<<ep;highest=max(highest,ep);
        Hid *h=NULL;
        for(int j=0;j<MAX_HID;j++)if(!hid[j].device){h=&hid[j];break;}
        if(!h)return false;
        h->device=d;h->ep=ep;h->kind=it[i].kind;h->len=it[i].maxpkt;
        h->live=false;
        if(!h->report)h->report=alloc(REPORT_STRIDE*HID_PENDING,REPORT_STRIDE);
        ring_init(&h->ring);added++;
        ep_context(input(d,ep+1),&h->ring,7,interval_for(d->speed,it[i].interval),it[i].maxpkt,it[i].maxpkt);
    }
    slot[0]=(slot[0]&0x7ffffff)|((u32)highest<<27);
    if(!command(c,12,d->slot,(u64)d->in,0)||!control(d,0,9,config,0,0)){
        return false;
    }
    if(is_hub&&!hub_power(d))return false;
    for(int i=0;i<MAX_HID;i++){
        Hid *h=hid+i;
        if(h->device!=d)continue;
        if(h->kind!=4){
            int k=0;
            while(k<n&&it[k].addr*2+1!=h->ep)k++;
            if(k==n){added--;continue;}
            HidLayout *layout=NULL;
            int bytes=it[k].descriptor;
            if(pen_partner(vid,pid,&it[k])){
                d->buf[0]=2;d->buf[1]=2;
                if(control(d,0x21,9,0x0302,it[k].number,2)){
                    h->kind=PEN_PARTNER;
                    /* Refresh the pen state even if firmware polled it first. */
                    control(d,0xa1,1,0x0102,it[k].number,7);
                }
            }else if(bytes&&control(d,0x81,6,0x2200,it[k].number,bytes))
                layout=hid_parse(d->buf,bytes,it[k].maxpkt);
            /* Report protocol is the power-on default. Only request boot
             * mode when the device advertises it and decoding failed. */
            if(!layout&&h->kind<3&&!control(d,0x21,11,0,it[k].number,0)){added--;continue;}
            if(!layout&&h->kind==5){added--;continue;}
            usb_input_open(&h->input,h->kind,layout);
            logf_("USB HID slot=%u endpoint=%d kind=%d length=%d map=%d flags=%d\n",
                    d->slot,h->ep,h->kind,h->len,layout!=NULL,h->input.flags);
        }
        h->live=true;arm(h);
    }
    return added>0;
}
/* Reuse DMA buffers only after a confirmed Disable Slot completion. */
static void release_slot(Controller *c,int id){
    if(!id||id>MAX_SLOTS)return;
    UsbDevice *d=c->devices+id;
    if(!d->slot)return;
    int port=d->port;
    for(int i=1;i<=d->ports;i++)if(d->child[i])release_slot(c,d->child[i]);
    d->ports=0;d->slot=0;
    for(int i=0;i<MAX_HID;i++)if(hid[i].device==d)release_hid(&hid[i]);
    for(int i=0;i<USB_DISKS;i++)if(media[i].device==d){
        usb_bot_stop(&media[i].bot);
    }
    if(!command(c,10,id,0,0)){
        c->failed=true;
        return;
    }
    c->dcbaa[id]=0;barrier();
    for(int i=0;i<USB_DISKS;i++)if(media[i].device==d)media[i].device=NULL;
    for(int i=0;i<MAX_HID;i++)if(hid[i].device==d)hid[i].device=NULL;
    logf_("USB released port=%d slot=%d\n",port,id);
}
static void detach(Controller *c,int port){
    int id=c->port_slots[port];c->port_slots[port]=0;
    release_slot(c,id);
}
static int enumerate(Controller *c,int port,u32 speed,UsbDevice *parent,u32 downstream){
    if(c->failed||speed<1||speed>5)return 255;
    int id=command(c,9,0,0,0);if(!id||id>(int)c->slots)return 255;
    UsbDevice *d=c->devices+id;
    /* Keep DMA allocations between connections, clear only the state. */
    u8 *input_=d->in,*output=d->out,*control_buf=d->buf;
    Trb *entries=d->ctrl.entries;
    *d=(UsbDevice){.c=c,.slot=id,.port=port,.speed=speed,.in=input_,.out=output,.buf=control_buf};
    d->ctrl.entries=entries;
    if(parent){
        d->depth=parent->depth+1;
        d->route=parent->route|(downstream<<(parent->depth*4));
        if(speed<=2)d->tt=parent->speed==3?(parent->slot|(downstream<<8)):parent->tt;
    }
    if(!d->in){
        d->in=alloc(4096,4096);d->out=alloc(4096,4096);d->buf=alloc(4096,4096);
    }else{
        memset(d->in,0,4096);memset(d->out,0,4096);memset(d->buf,0,4096);
    }
    ring_init(&d->ctrl);c->dcbaa[id]=(u64)d->out;
    if(!address(d)||!configure(d)){
        release_slot(c,id);
        return 255;
    }
    return id;
}
static bool hub_status(UsbDevice *hub,int port,u32 *out){
    if(!control(hub,0xa3,0,0,port,4))return false;
    memcpy(out,hub->buf,4);return true;
}
static bool hub_reset(UsbDevice *d,int port,u32 *status){
    if(!hub_feature(d,port,4,true))return false;
    for(int k=0;k<20;k++){
        delay_us(10000);
        if(!hub_status(d,port,status)||!(*status&1))return false;
        if(!(*status&16)&&(*status&2)){
            if((*status&(1u<<20))&&!hub_feature(d,port,20,false))return false;
            delay_us(10000);
            return true;
        }
    }
    return false;
}
static void service_port(UsbDevice *hub,int p,bool initial){
    u32 status;
    if(!hub_status(hub,p,&status))return;
    u32 changes=status>>16;
    for(int i=0;i<5;i++)if(changes&(1u<<i))hub_feature(hub,p,16+i,false);
    bool occupied=(status&1)&&!(status&8);
    if(hub->child[p]&&(!occupied||(changes&1)||(!(status&2)&&hub->child[p]!=255))){
        release_slot(hub->c,hub->child[p]);
        hub->child[p]=0;
    }
    if(!occupied||changes&1)hub->due[p]=0;
    if(!occupied||hub->child[p])return;
    if(!initial){
        if(!hub->due[p])hub->due[p]=millis()+110;
        if(millis()<hub->due[p])return;
    }
    hub->due[p]=0;
    if(!hub_reset(hub,p,&status)){hub->child[p]=255;return;}
    int speed=(status&1024)?3:(status&512)?2:1;
    logf_("USB downstream hub=%u port=%u speed=%d\n",hub->slot,p,speed);
    hub->child[p]=enumerate(hub->c,hub->port,speed,hub,p);
}
static void poll_hubs(Controller *c,bool initial){
    u64 now=millis();
    for(int j=1;j<=(int)c->slots&&!c->failed;j++){
        UsbDevice *d=c->devices+j;
        if(!d->ports||!d->slot)continue;
        u32 bits=d->changes;d->changes=0;
        if(now>=d->last_poll){
            /* An occasional check also handles hubs with a missed event. */
            bits|=1u<<(1+d->poll_port++%d->ports);
            d->last_poll=now+1500;
        }
        if(bits&1){
            if(control(d,0xa0,0,0,0,4)){
                u8 changes=d->buf[2];
                for(int b=0;b<2;b++)if(changes&(1<<b))control(d,0x20,1,b,0,0);
            }
        }
        for(int p=1;p<=d->ports&&!c->failed;p++)
            if((bits&(1u<<p))||(d->due[p]&&now>=d->due[p]))service_port(d,p,initial);
        if(d->rearm&&!d->changes){
            d->rearm=false;
            for(int k=0;k<MAX_HID;k++)if(hid[k].live&&hid[k].device==d&&hid[k].kind==4)arm(hid+k);
        }
    }
}
static void attach(Controller *c,int port){
    R *ps=c->op+0x100+4*(port-1);u32 state=ps[0];
    if(!(state&1)||c->failed||c->port_slots[port])return;
    /* Reset USB2 ports. A SuperSpeed port is normally already enabled. */
    if(!(state&2)||((state>>10)&15)<4){
        ps[0]=(state&0x0e00u)|0x200|16;
        if(!wait_state(ps,18,2,300))return;
        delay_us(10000);
    }
    state=ps[0];if((state&3)!=3)return;
    ps[0]=(state&0x0e00u)|0x200|(state&0xfe0000u);
    c->port_slots[port]=enumerate(c,port,(state>>10)&15,NULL,0);
}
static void poll_ports(Controller *c){
    u64 now=millis();
    if(now<c->last_probe)return;
    c->last_probe=now+100;
    for(int i=1;i<=(int)c->ports&&!c->failed;i++){
        R *ps=c->op+0x100+4*(i-1);
        u32 state=*ps;
        bool present=state&1,change=state&(1u<<17);
        if(state&0xfe0000u)*ps=(state&0xe00)|(state&0xfe0000u);
        if(c->port_slots[i]&&(!present||change))detach(c,i);
        if(!present||change)c->debounce[i]=0;
        if(!present||c->port_slots[i])continue;
        if(!c->debounce[i])c->debounce[i]=now+90;
        else if(now>=c->debounce[i]){
            c->debounce[i]=0;
            attach(c,i);
            if(!c->port_slots[i])c->port_slots[i]=255;
        }
    }
}
static bool start(Controller *c,Pci *p){
    if(!p->bar[0]||(p->bar[0]&1))return false;
    R *base=map_mmio(p->bar[0],0x10000);if(!base)return false;
    pci_enable(p,false);
    u32 header=base[0],hcc=base[4],params=base[1],hcs2=base[2];
    if(header==0xffffffff||(header&255)<32||(base[5]&~3u)>0xf800||(base[6]&~31u)>0xf800)return false;
    c->slots=min(params&255,MAX_SLOTS);c->ports=params>>24;c->ctx=(hcc&4)?64:32;
    c->op=base+((header&255)>>2);c->db=base+((base[5]&~3u)>>2);
    c->intr=base+((base[6]&~31u)>>2)+8;
    for(u32 off=hcc>>16,i=0;off&&off<16382&&i<64;i++){
        R *ext=base+off;
        if((ext[0]&255)==1){
            ext[0]|=1u<<24;
            if(!wait_state(ext,1u<<16,0,1000))return false;
            ext[1]&=~0xe011u;break;
        }
        u32 next=(ext[0]>>8)&255;if(!next)break;off+=next;
    }
    R *op=c->op;op[0]&=~5u;
    if(!wait_state(op+1,1,1,250))return false;
    op[0]|=2;delay_us(1000);
    if(!wait_state(op,2,0,1000)||!wait_state(op+1,1<<11,0,1000)||!(op[2]&1))return false;
    int scratch=((hcs2>>27)&31)|((hcs2>>16)&0x3e0);
    if(scratch>128||!c->slots||!c->ports)return false;
    c->dcbaa=alloc(4096,4096);
    if(scratch){
        u64 *pages=alloc(4096,4096);
        for(int j=0;j<scratch;j++)pages[j]=(u64)alloc(4096,4096);
        c->dcbaa[0]=(u64)pages;
    }
    ring_init(&c->cmd);
    /* One physically aligned segment, never straddling a 64 KiB boundary. */
    _Static_assert(EVENT_N*sizeof(Trb)<=65536,"xHCI event ring segment");
    c->ev.entries=alloc(EVENT_N*sizeof(Trb),EVENT_N*sizeof(Trb));
    c->ev.at=0;c->ev.cycle=1;
    Trb *erst=alloc(64,64);erst->ptr=(u64)c->ev.entries;erst->size=EVENT_N;
    op[14]=c->slots;write64(op+12,(u64)c->dcbaa);write64(op+6,(u64)c->cmd.entries|1);
    c->intr[0]=0;c->intr[2]=1;write64(c->intr+6,(u64)c->ev.entries);write64(c->intr+4,(u64)erst);
    barrier();op[0]=1;
    if(!wait_state(op+1,1,0,250))return false;
    logf_("xHCI %04x:%04x ports=%u slots=%u context=%u\n",p->vendor,p->device,c->ports,c->slots,c->ctx);
    for(int j=1;j<=(int)c->ports;j++)attach(c,j);
    poll_hubs(c,true);
    return true;
}
void usb_init(void){
    classic_init();
    for(int i=0;i<pci_count&&nctrl<MAX_XHCI;i++){
        Pci *p=&pci[i];
        if(p->cl==12&&p->sub==3&&p->pi==0x30){
            Controller *c=&controllers[nctrl++];
            if(!start(c,p)){c->failed=true;logf_("xHCI unavailable\n");}
        }
    }
}
void usb_poll(void){
    classic_poll();
    for(int i=0;i<nctrl;i++){
        Controller *c=controllers+i;if(c->failed)continue;
        Trb e;
        for(int n=0;n<EVENT_N&&event(c,&e);n++){
            int type=(e.flags>>10)&63;
            if(type==32)process_hid(c,e);
            if(type==34)c->last_probe=0;
        }
        poll_ports(c);poll_hubs(c,false);
    }
    if(!usb_keyboard)return;
    u64 t=millis();
    for(int i=0;i<MAX_HID;i++){
        Hid *h=&hid[i];
        if(h->live)usb_input_repeat(&h->input,t);
    }
}
