/* Address zero is used only during reset and enumeration. The kernel
 * serializes setup transfers. Interrupt endpoints have their own schedules,
 * so an idle keyboard cannot block storage reads or another pointer. */
#include "usb_classic.h"
enum { MAX_DEVICES=32,UNSUPPORTED=255 };
struct ClassicDevice {
    ClassicHost *host;
    UsbPipe ctrl;
    int depth,ports;
    UsbPort downstream[CLASSIC_PORTS];
    u32 changes;
    u64 next_check;
    u8 check_port;
};
typedef struct {
    ClassicDevice *device;
    UsbBot bot;
    UsbPipe in,out;
} ClassicDisk;
static ClassicHost hosts[CLASSIC_MAX];
static int host_count;
static ClassicDevice devices[MAX_DEVICES];
static ClassicDisk disks[USB_DISKS];

void *classic_bulk_port(int i){
    return i>=0&&i<USB_DISKS&&disks[i].bot.ready?&disks[i].bot:NULL;
}
static int bulk(void *ctx,bool read,void *buffer,int bytes){
    ClassicDisk *disk=ctx;
    if(!disk->device||!disk->bot.ready)return -1;
    ClassicHost *c=disk->device->host;
    UsbPipe *p=read?&disk->in:&disk->out;
    int done=0;
    while(done<bytes){
        u8 *buf=(u8*)buffer+done;
        int len=min(4096-((u64)buf&4095),bytes-done);
        int got=c->failed?-1:c->ops->transfer(c,p,NULL,read,buf,len);
        if(got<0||got>len){
            usb_bot_stop(&disk->bot);
            logf_("%s storage transfer failed\n",c->ops->name);
            return -1;
        }
        done+=got;
        if(got<len)break;
    }
    return done;
}
static bool control(ClassicDevice *d,u8 type,u8 req,u16 value,u16 index,u16 length){
    ClassicHost *c=d->host;
    if(c->failed||length>4096)return false;
    *c->request=(UsbRequest){type,req,value,index,length};
    if(length&&(type&128))memset(c->data,0,length);
    return c->ops->transfer(c,&d->ctrl,c->request,type&128,c->data,length)==length;
}
static bool hub_feature(ClassicDevice *d,int port,int selector,bool set){
    return control(d,0x23,set?3:1,selector,port,0);
}
static bool hub_status(ClassicDevice *d,int port,u32 *status){
    if(!control(d,0xa3,0,0,port,4))return false;
    memcpy(status,d->host->data,4);return true;
}
static bool hub_power(ClassicDevice *d){
    if(d->depth>=4||!control(d,0xa0,6,0x2900,0,7))return false;
    u8 *b=d->host->data;
    if(b[0]<7||b[1]!=0x29||!b[2]||b[2]>CLASSIC_PORTS)return false;
    d->ports=b[2];
    int wait=max(20,b[5]*2+2),power=b[3]&3;
    if(power<2)for(int i=1;i<=d->ports;i++)if(!hub_feature(d,i,8,true))return false;
    delay_us(wait*1000);
    d->next_check=millis()+1500;
    logf_("%s hub address=%d ports=%d\n",d->host->ops->name,d->ctrl.address,d->ports);
    return true;
}
static int downstream_reset(ClassicDevice *d,int port){
    if(!hub_feature(d,port,4,true))return 0;
    for(int i=0;i<12;i++){
        delay_us(10000);
        u32 state;
        if(!hub_status(d,port,&state)||!(state&1))return 0;
        if((state&0x12)==2){
            if(state&(1u<<20))hub_feature(d,port,20,false);
            delay_us(10000);
            return state&(1u<<10)?USB_HIGH:state&(1u<<9)?USB_LOW:USB_FULL;
        }
    }
    return 0;
}
static void stop_input(ClassicHost *c,int i){
    Listener *l=c->input+i;
    if(!l->device)return;
    c->ops->stop(c,i);
    usb_input_close(&l->input);
    l->device=NULL;l->next=l->count=0;
}
static void remove_device(int id){
    if(id<1||id>MAX_DEVICES)return;
    ClassicDevice *d=devices+id-1;
    ClassicHost *c=d->host;
    if(!c)return;
    for(int i=0;i<d->ports;i++)remove_device(d->downstream[i].id);
    for(int i=0;i<CLASSIC_INPUTS;i++)if(c->input[i].device==d)stop_input(c,i);
    for(int i=0;i<USB_DISKS;i++)if(disks[i].device==d){
        usb_bot_stop(&disks[i].bot);disks[i].device=NULL;
    }
    logf_("%s released address=%d\n",c->ops->name,id);
    memset(d,0,sizeof *d);
}
static bool packet_ok(int size){
    return size==8||size==16||size==32||size==64;
}
static UsbPipe make_pipe(UsbPipe base,int ep,int packet,int interval){
    base.ep=ep;base.packet=packet;base.toggle=0;
    base.interval=base.speed==USB_HIGH?(u8)clamp(interval,1,16):clamp(interval,1,255);
    return base;
}
static bool mass_storage(ClassicDevice *d,int total,int configuration){
    ClassicHost *c=d->host;
    if(d->ctrl.speed==USB_LOW)return false;
    int in,out,rx,tx;
    if(!usb_bot_pipes(c->data,total,&in,&out,&rx,&tx))return false;
    if(d->ctrl.speed==USB_HIGH?(rx!=512||tx!=512):(!packet_ok(rx)||!packet_ok(tx)))return false;
    int i=0;
    while(i<USB_DISKS&&disks[i].device)i++;
    if(i==USB_DISKS||!control(d,0,9,configuration,0,0))return false;
    ClassicDisk *disk=&disks[i];
    disk->in=make_pipe(d->ctrl,in,rx,0);disk->out=make_pipe(d->ctrl,out,tx,0);
    disk->device=d;usb_bot_start(&disk->bot,disk,bulk);
    logf_("%s storage address=%d read-only\n",c->ops->name,d->ctrl.address);
    return true;
}
static bool configure(ClassicDevice *d,int address){
    ClassicHost *c=d->host;
    u8 *b=c->data;
    if(!control(d,0x80,6,0x100,0,8)||b[0]<18||b[1]!=1||!packet_ok(b[7]))return false;
    d->ctrl.packet=b[7];
    if((d->ctrl.speed==USB_LOW&&b[7]!=8)||(d->ctrl.speed==USB_HIGH&&b[7]!=64))return false;
    if(!control(d,0,5,address,0,0))return false;
    delay_us(5000);d->ctrl.address=address;
    if(!control(d,0x80,6,0x100,0,18)||b[0]<18||b[1]!=1||!b[17])return false;
    u16 vid=b[8]|b[9]<<8,pid=b[10]|b[11]<<8;
    logf_("%s address=%d speed=%d device=%04x:%04x\n",c->ops->name,address,d->ctrl.speed,vid,pid);
    if(!control(d,0x80,6,0x200,0,9)||b[0]!=9||b[1]!=2)return false;
    int size=b[2]|b[3]<<8;
    if(size<9||size>4096||!control(d,0x80,6,0x200,0,size))return false;
    int cfg=b[5];
    Interface items[4];
    int n=usb_interfaces(b,size,d->ctrl.speed,items,vid==0x0627&&pid==1);
    if(!n)return mass_storage(d,size,cfg);
    if(!control(d,0,9,cfg,0,0))return false;
    if(items[0].kind==4&&(n!=1||!hub_power(d)))return false;
    int added=0;
    for(int k=0;k<n;k++){
        Interface *it=items+k;
        int maxpkt=d->ctrl.speed==USB_LOW?8:d->ctrl.speed==USB_FULL?64:1024;
        if((it->kind==4&&!d->ports)||!it->maxpkt||it->maxpkt>maxpkt)continue;
        int i=0;
        while(i<CLASSIC_INPUTS&&c->input[i].device)i++;
        if(i==CLASSIC_INPUTS)break;
        HidLayout *layout=NULL;
        if(pen_partner(vid,pid,it)){
            b[0]=2;b[1]=2;
            if(control(d,0x21,9,0x0302,it->number,2)){
                it->kind=PEN_PARTNER;
                /* Refresh the pen state even if firmware polled it first. */
                control(d,0xa1,1,0x0102,it->number,7);
            }
        }else if(it->kind!=4&&it->descriptor&&control(d,0x81,6,0x2200,it->number,it->descriptor))
            layout=hid_parse(b,it->descriptor,it->maxpkt);
        if(!layout&&it->kind<3&&!control(d,0x21,11,0,it->number,0))continue;
        if(!layout&&it->kind==5)continue;
        Listener *l=c->input+i;
        if(!l->report){
            /* An EHCI slot can be reused at a different speed. UHCI and
             * OHCI cannot address a high speed interrupt endpoint. */
            l->stride=c->ops==&ehci_ops?1024:64;
            l->report=alloc(INPUT_PENDING*l->stride,l->stride);
        }
        l->device=d;l->kind=it->kind;l->pipe=make_pipe(d->ctrl,it->addr,it->maxpkt,it->interval);
        l->next=0;l->count=l->kind==4?1:INPUT_PENDING;
        usb_input_open(&l->input,l->kind,layout);
        c->ops->attach(c);
        if(c->failed)return false;
        c->ops->arm(c,i);added++;
        logf_("%s input address=%d endpoint=%d kind=%d map=%d flags=%d\n",c->ops->name,address,it->addr,l->kind,layout!=NULL,l->input.flags);
    }
    return added>0&&!c->failed;
}
static void probe(ClassicHost *c,ClassicDevice *hub,int index,bool initial){
    UsbPort *port=hub?&hub->downstream[index]:&c->root[index];
    int p=index+1;
    bool change=false,attached;
    if(!hub)attached=c->ops->online(c,index,&change);
    else{
        u32 state;
        if(!hub_status(hub,p,&state))return;
        attached=(state&1)!=0;change=!!(state&(1u<<16));
        for(int bit=16;bit<=20;bit++)if(state&(1u<<bit))hub_feature(hub,p,bit,false);
    }
    if(port->id&&(change||!attached)){
        remove_device(port->id);*port=(UsbPort){0};
    }
    if(!attached){port->due=0;return;}
    if(port->id||c->failed)return;
    u64 now=millis();
    if(!initial&&(change||!port->due)){port->due=now+110;return;}
    if(now<port->due)return;
    port->due=0;
    int id=1;
    while(id<=MAX_DEVICES&&devices[id-1].host)id++;
    if(id>MAX_DEVICES){port->id=UNSUPPORTED;return;}
    int speed=hub?downstream_reset(hub,p):c->ops->reset(c,index);
    if(!speed){port->id=UNSUPPORTED;return;}
    ClassicDevice *d=devices+id-1;
    *d=(ClassicDevice){.host=c,.ctrl={.speed=speed,.packet=speed==USB_HIGH?64:8}};
    if(hub){
        d->depth=hub->depth+1;
        if(speed!=USB_HIGH){
            d->ctrl.hub=hub->ctrl.speed==USB_HIGH?hub->ctrl.address:hub->ctrl.hub;
            d->ctrl.port=hub->ctrl.speed==USB_HIGH?p:hub->ctrl.port;
        }
    }
    if(!configure(d,id)){
        logf_("%s unsupported port=%d address=%d\n",c->ops->name,p,id);
        /* Even unhandled devices may retain an assigned address until
         * unplugged. Keep the address reserved and all endpoints inert. */
        for(int i=0;i<CLASSIC_INPUTS;i++)if(c->input[i].device==d)stop_input(c,i);
        d->ports=0;
    }
    port->id=id;
    for(int i=0;i<d->ports&&!c->failed;i++)probe(c,d,i,true);
}
static void start_hosts(u8 kind,const HostOps *ops){
    for(int i=0;i<pci_count&&host_count<CLASSIC_MAX;i++){
        Pci *p=&pci[i];
        if(p->cl!=12||p->sub!=3||p->pi!=kind)continue;
        ClassicHost *c=&hosts[host_count++];
        c->ops=ops;c->request=alloc(16,16);c->data=alloc(4096,4096);
        if(!ops->start(c,p)||c->ports<1||c->ports>CLASSIC_PORTS){
            logf_("%s unavailable\n",ops->name);c->failed=true;continue;
        }
        logf_("%s %04x:%04x ports=%d\n",ops->name,p->vendor,p->device,c->ports);
        for(int j=0;j<c->ports&&!c->failed;j++)probe(c,NULL,j,true);
        c->next_probe=millis()+150;
    }
}
void classic_init(void){
    /* EHCI hands low and full speed root ports to its companions. */
    start_hosts(0x20,&ehci_ops);
    start_hosts(0,&uhci_ops);
    start_hosts(0x10,&ohci_ops);
}
void classic_poll(void){
    for(int n=0;n<host_count;n++){
        ClassicHost *c=hosts+n;
        if(c->failed)continue;
        u64 now=millis();
        for(int i=0;i<CLASSIC_INPUTS;i++){
            Listener *l=c->input+i;
            if(!l->device)continue;
            /* Only read retired descriptors. Keep the whole batch owned
             * until it drains, even if only one packet was available. */
            while(l->next<l->count){
                int got=c->ops->poll(c,i);
                if(got==USB_PENDING)break;
                if(got<0||got>l->pipe.packet){stop_input(c,i);break;}
                const u8 *p=report_buffer(l,l->next++);
                if(l->kind==4)l->device->changes|=(got?p[0]:0)|(got>=2?(u32)p[1]<<8:0);
                else usb_input_report(&l->input,p,got);
            }
            if(!l->device)continue;
            if(l->next==l->count){l->next=0;c->ops->arm(c,i);}
            usb_input_repeat(&l->input,now);
        }
        if(now>=c->next_probe){
            for(int i=0;i<c->ports&&!c->failed;i++)probe(c,NULL,i,false);
            c->next_probe=now+110;
        }
        for(int i=0;i<MAX_DEVICES&&!c->failed;i++){
            ClassicDevice *d=devices+i;
            if(d->host!=c||!d->ports)continue;
            if(now>=d->next_check){
                d->changes|=1u<<(d->check_port+1);
                d->check_port=(d->check_port+1)%d->ports;d->next_check=now+600;
            }
            for(int j=0;j<d->ports;j++){
                u32 mask=1u<<(j+1);
                if((d->changes&mask)||(d->downstream[j].due&&now>=d->downstream[j].due)){
                    d->changes&=~mask;probe(c,d,j,false);
                }
            }
        }
    }
}
