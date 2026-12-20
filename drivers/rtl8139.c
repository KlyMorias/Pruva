/* RTL8139 in legacy mode. 8 KiB circular RX ring with a spill area
 * and four persistent PCI bus-master TX buffers, polled from the GUI loop. */
#include "nic.h"
enum {
    TS=0x10,TA=0x20,RBSTART=0x30,CMD=0x37,CAPR=0x38,IMR=0x3c,ISR=0x3e,
    TCR=0x40,RCR=0x44,CFG1=0x52,MSR=0x58, RING=8192,BUF=2048
};
static u16 base,at;
static u8 *ring,*send;
static int tx;
static void arm_rx(void){
    at=0;
    out32(base+RBSTART,(u64)ring);
    out16(base+CAPR,0xfff0);
    /* 8 KiB, unlimited DMA burst, 1 KiB FIFO threshold, allow overflow
     * into the allocated spill tail, accept our unicast and broadcast. */
    out32(base+RCR,(6<<13)|(7<<8)|(1<<7)|0x0a);
}
static bool probe(Pci *p){
    if(p->vendor!=0x10ec||p->device!=0x8139||!(p->bar[0]&1)||p->bar[0]>=0xff00)return false;
    base=p->bar[0]&~3u;
    if(!base)return false;
    pci_enable(p,true);
    out8(base+CFG1,0);
    out8(base+CMD,16);
    u64 end=millis()+200;
    while(in8(base+CMD)&16){if(millis()>=end)return false;relax();}
    out16(base+IMR,0);
    u8 any=0;
    for(int j=0;j<6;j++)any|=net.mac[j]=in8(base+j);
    if(!any||net.mac[0]&1)return false;
    ring=alloc(RING+16+BUF,4096);send=alloc(4*BUF,4096);
    out32(base+RBSTART,(u64)ring);
    for(int i=0;i<4;i++)out32(base+TA+i*4,(u64)(send+i*BUF));
    out8(base+CMD,12);
    out32(base+TCR,(3<<24)|(6<<8));
    arm_rx();out16(base+ISR,0xffff);
    COPY(net.device,"Realtek RTL8139");
    return true;
}
static bool link(void){return !(in8(base+MSR)&4);}
static bool transmit(const void *frame,int len){
    if(len<14||len>1518)return false;
    for(int j=0;j<4;j++){
        int i=(tx+j)%4;
        if(!(in32(base+TS+i*4)&(1<<13)))continue;
        u8 *s=send+BUF*i;
        memcpy(s,frame,len);
        if(len<60)memset(s+len,0,60-len);
        barrier();out32(base+TS+i*4,(4<<16)|max(60,len));
        tx=(i+1)%4;return true;
    }
    return false;
}
static int receive(void *frame){
    u16 isr=in16(base+ISR);
    if(isr==0xffff)return 0;
    if(isr)out16(base+ISR,isr);
    if(in8(base+CMD)&1)return 0;
    barrier();
    const u8 *p=ring+at;
    u32 code=*(volatile u32*)p;
    int n=code>>16;
    if(n==0xfff0)return 0;
    if(n<18||n>1522||(isr&0x50)){
        out8(base+CMD,4);out8(base+CMD,12);arm_rx();return -1;
    }
    bool ok=(code&0x3f)==1;
    if(ok)memcpy(frame,p+4,n-4);
    at=(at+n+7)&(RING-4);
    barrier();out16(base+CAPR,at-16);
    return ok?n-4:-1;
}
const Adapter realtek_8139={probe,transmit,receive,link};
