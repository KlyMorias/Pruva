#include "virtio.h"
enum { PCI_VENDOR_CAP=9, COMMON=1, NOTIFY=2, DEVICE=4, ACK=1, DRIVER=2, READY=4, FEATURES_OK=8, FAILED=128 };
static bool capabilities(Pci *p,VirtDevice *v){
    if(!(pci_read(p,4)&(1u<<20)))return false;
    int at=pci_read(p,0x34)&252;
    for(int count=0;count<48&&at>=64;count++){
        u32 cap=pci_read(p,at);
        int next=cap>>8&252,length=cap>>16&255,kind=cap>>24;
        if((cap&255)==PCI_VENDOR_CAP&&length>=16&&at+length<=256&&
           (kind==COMMON||kind==NOTIFY||kind==DEVICE)){
            u32 bar=pci_read(p,at+4)&255,off=pci_read(p,at+8),len=pci_read(p,at+12);
            if(bar>=6||!p->bar[bar]||(p->bar[bar]&1)||!len||len>(1u<<22)||
                off>0xffffffffu-len||p->bar[bar]>=(1ull<<46))return false;
            u64 base=p->bar[bar]+off;
            if(kind==COMMON&&len>=sizeof(VirtCommon)&&!(base&3))v->cfg=map_mmio(base,sizeof(VirtCommon));
            if(kind==NOTIFY&&length>=20&&!(base&1)){
                v->multiplier=pci_read(p,at+16);v->notify_size=len;
                v->notify=map_mmio(base,len);
            }
            if(kind==DEVICE){v->device=map_mmio(base,len);v->device_size=len;}
        }
        if(next==at)return false;
        at=next;
    }
    return v->cfg&&v->notify&&v->device;
}
void virt_disable(VirtDevice *v){
    v->failed=true;
    if(v->cfg)v->cfg->status|=FAILED;
}
bool virt_start(Pci *p,VirtDevice *v,u32 required,u32 optional,int device_min){
    memset(v,0,sizeof *v);
    if(!capabilities(p,v)||v->device_size<(u32)device_min)return false;
    pci_enable(p,false);
    volatile VirtCommon *c=v->cfg;
    c->status=0;
    u64 until=millis()+400;
    while(c->status){if(millis()>=until)return false;relax();}
    c->status=ACK;
    c->status=ACK|DRIVER;
    c->device_select=1;
    if(!(c->device_features&1)){virt_disable(v);return false;}
    c->device_select=0;
    u32 features=c->device_features;
    if((features&required)!=required){virt_disable(v);return false;}
    v->features=features&(required|optional);
    c->driver_select=0;c->driver_features=v->features;
    c->driver_select=1;c->driver_features=1; /* VIRTIO_F_VERSION_1 */
    c->status=ACK|DRIVER|FEATURES_OK;
    if(!(c->status&FEATURES_OK)){virt_disable(v);return false;}
    return true;
}
bool virt_queue(VirtDevice *v,VirtQueue *q,u16 id,u16 limit){
    volatile VirtCommon *c=v->cfg;
    if(v->failed||id>=c->queues||limit>VQ_MAX)return false;
    c->select=id;
    if(c->enabled)return false;
    u16 size=c->size;
    if(size<4||size>32768)return false;
    int n=1;while(n*2<=min(size,limit))n*=2;
    u64 at=(u64)c->notify_at*v->multiplier;
    if((at&1)||at+2>v->notify_size)return false;
    *q=(VirtQueue){.len=n,.id=id,.notify=(volatile u16*)(v->notify+at)};
    q->desc=alloc(n*16,64);
    q->available=alloc(6+2*n,16);
    q->done=alloc(6+8*n,16);
    q->used=(volatile VirtUsed*)(q->done+2);
    q->available[0]=1; /* polling */
    c->size=n;c->vector=0xffff;
    c->desc=(u64)q->desc;c->avail=(u64)q->available;c->used=(u64)q->done;
    barrier();c->enabled=1;
    return c->enabled==1;
}
bool virt_ready(VirtDevice *v){
    barrier();
    v->cfg->status=ACK|DRIVER|FEATURES_OK|READY;
    return v->cfg->status==(ACK|DRIVER|FEATURES_OK|READY);
}
void virt_offer(VirtQueue *q,u16 first){
    q->available[2+(q->head&(q->len-1))]=first;
    barrier();q->available[1]=++q->head;
}
void virt_kick(VirtQueue *q){barrier();*q->notify=q->id;}
int virt_receive(VirtDevice *v,VirtQueue *q,VirtUsed *used){
    if(v->failed)return -1;
    u16 ready=q->done[1]-q->tail;
    if(!ready)return 0;
    if(ready>q->len||ready>(u16)(q->head-q->tail)){virt_disable(v);return -1;}
    barrier();
    *used=q->used[q->tail&(q->len-1)];
    if(used->id>=q->len){virt_disable(v);return -1;}
    q->tail++;
    return 1;
}
