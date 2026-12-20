/* Virtio 1.x network device. One non-mergeable buffer per frame.
 * No host-side segmentation, checksums or offloads are negotiated. */
#include "virtio.h"
#include "nic.h"
enum { BUF=2048, HDR=12, F_MAC=1<<5, F_STATUS=1<<16 };
static VirtDevice card;
static VirtQueue rx,tx;
static u8 *in,*out;
static bool free_tx[VQ_MAX];

static bool probe(Pci *d){
    if(d->vendor!=0x1af4||(d->device!=0x1000&&d->device!=0x1041))return false;
    if(!virt_start(d,&card,F_MAC,F_STATUS,6))return false;
    if(((card.features&F_STATUS)&&card.device_size<8)||
       !virt_queue(&card,&rx,0,64)||!virt_queue(&card,&tx,1,32))goto fail;
    u8 found=0;
    for(int i=0;i<6;i++){net.mac[i]=card.device[i];found|=net.mac[i];}
    if(!found||(net.mac[0]&1))goto fail;
    in=alloc(rx.len*BUF,4096);out=alloc(tx.len*BUF,4096);
    for(int i=0;i<rx.len;i++){
        rx.desc[i]=(VirtDesc){(u64)(in+i*BUF),BUF,VQ_WRITE,0};
        virt_offer(&rx,i);
    }
    for(int i=0;i<tx.len;i++)free_tx[i]=true;
    if(!virt_ready(&card))goto fail;
    virt_kick(&rx);
    COPY(net.device,"VirtIO Net");return true;
fail:
    virt_disable(&card);return false;
}
static bool link(void){
    return !card.failed&&(!(card.features&F_STATUS)||(card.device[6]&1));
}
static bool transmit(const void *frame,int n){
    if(card.failed||n<14||n>1518)return false;
    VirtUsed used;
    while(virt_receive(&card,&tx,&used)>0)free_tx[used.id]=true;
    if(card.failed)return false;
    for(int i=0;i<tx.len;i++)if(free_tx[i]){
        u8 *buf=out+i*BUF;
        memset(buf,0,HDR);memcpy(buf+HDR,frame,n);
        tx.desc[i]=(VirtDesc){(u64)buf,HDR+n,0,0};
        free_tx[i]=false;
        virt_offer(&tx,i);virt_kick(&tx);
        return true;
    }
    return false;
}
static int receive(void *frame){
    VirtUsed used;
    if(virt_receive(&card,&rx,&used)<=0)return 0;
    u8 *buf=in+used.id*BUF;
    int n=-1;
    if(used.len>=14+HDR&&used.len<=1518+HDR&&buf[0]==0&&buf[1]==0){
        n=used.len-HDR;memcpy(frame,buf+HDR,n);
    }
    virt_offer(&rx,used.id);virt_kick(&rx);
    return n;
}
const Adapter virtio_net={probe,transmit,receive,link};
