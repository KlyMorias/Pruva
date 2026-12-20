/* Intel 8254x and 82574L legacy descriptors.  DMA memory lives in
 * the identity-mapped arena.  The event loop polls, so mask all device IRQs. */
#include "pci.h"
#include "io.h"
#include "platform.h"
#include "nic.h"

enum {
    CTRL=0, STATUS=8, ICR=0xc0, IMC=0xd8, RCTL=0x100, TCTL=0x400, TIPG=0x410,
    RDBAL=0x2800, RDLEN=0x2808, RDH=0x2810, RDT=0x2818, TDBAL=0x3800,
    TDLEN=0x3808, TDH=0x3810, TDT=0x3818, MTA=0x5200, RAL=0x5400, RAH=0x5404,
    RFCTL=0x5008, RXCSUM=0x5000, RXDCTL=0x2828, TXDCTL=0x3828,
    CTRL_EXT=0x18, EERD=0x14, RDLEN1=0x2908, TDLEN1=0x3908,
    RX_N=64, TX_N=32, DMA_SIZE=2048
};
typedef struct PACK { u64 addr; u16 len,checksum; u8 status,errors; u16 special; } Rx;
typedef struct PACK { u64 addr; u16 len; u8 cso,cmd,status,css; u16 special; } Tx;
_Static_assert(sizeof(Rx)==16 && sizeof(Tx)==16,"descriptor sizes");
static volatile u32 *regs;
static volatile Rx *rx;
static volatile Tx *tx;
static int rd,wr;

static u32 read_reg(int reg){return regs[reg/4];}
static void write_reg(int reg,u32 value){regs[reg/4]=value;}
static void address(int reg,u64 val){write_reg(reg,val);write_reg(reg+4,val>>32);}

static bool eeprom_mac(u32 *low,u32 *high){
    u16 words[3]={0};
    for(int i=0;i<3;i++){
        write_reg(EERD,(i<<2)|1);
        u32 value=0;
        for(int tries=0;tries<250;tries++){
            value=read_reg(EERD);
            if(value&2)break;
            delay_us(10);
        }
        if(!(value&2)||value==~0u)return false;
        words[i]=value>>16;
    }
    *low=((u32)words[1]<<16)|words[0];*high=words[2];
    return true;
}
static bool intel_init(Pci *d){
    bool pcie=d->device==0x10d3;
    if(!d->bar[0]||(d->bar[0]&1))return false;
    regs=map_mmio(d->bar[0],128*1024);
    if(!regs)return false;
    pci_enable(d,false);
    if(read_reg(STATUS)==0xffffffff)return false;
    write_reg(IMC,~0u);
    write_reg(RCTL,0);
    write_reg(TCTL,0);
    (void)read_reg(STATUS);
    delay_us(1000);
    u32 low=read_reg(RAL),high=read_reg(RAH);
    if(pcie&&(!(low|(high&0xffff))||(low&1))&&!eeprom_mac(&low,&high))return false;
    if(!(low|(high&0xffff))||(low&1))return false;
    if(pcie){
        /* Firmware may have used extended descriptors or multiple queues.
         * Reset descriptor format before the first queue is published.
         * One legacy RX/TX pair, no RSS or checksum offload. */
        write_reg(0x5818,0); /* MRQC */
        write_reg(RFCTL,read_reg(RFCTL)&~(1u<<15));
        write_reg(RXCSUM,0);
        write_reg(CTRL_EXT,read_reg(CTRL_EXT)|(1u<<28));
        write_reg(RDLEN1,0);write_reg(TDLEN1,0);
    }
    memcpy(net.mac,&low,4);
    memcpy(net.mac+4,&high,2);
    write_reg(RAL,low);
    write_reg(RAH,(high&65535)|(1u<<31));
    for(int i=0;i<128;i++)write_reg(MTA+4*i,0);
    write_reg(CTRL,(read_reg(CTRL)&~((1<<3)|(1<<11)|(1<<12)))|(1<<5)|(1<<6));
    rd=wr=0;
    rx=alloc(sizeof(*rx)*RX_N,128);
    tx=alloc(sizeof(*tx)*TX_N,128);
    for(int i=0;i<RX_N;i++)rx[i].addr=(u64)alloc(DMA_SIZE,16);
    for(int i=0;i<TX_N;i++){
        tx[i].addr=(u64)alloc(DMA_SIZE,16);
        tx[i].status=1;
    }
    barrier();
    address(RDBAL,(u64)rx);
    write_reg(RDLEN,RX_N*sizeof(*rx));
    write_reg(RDH,0);write_reg(RDT,RX_N-1);
    address(TDBAL,(u64)tx);
    write_reg(TDLEN,TX_N*sizeof(*tx));
    write_reg(TDH,0);write_reg(TDT,0);
    if(pcie){
        /* Flush write-backs even for a single packet on a quiet link. */
        write_reg(RXDCTL,1u<<16);
        write_reg(TXDCTL,(1u<<24)|(1u<<16));
    }
    write_reg(TIPG,10|(8<<10)|(6<<20));
    write_reg(TCTL,2|8|(15<<4)|(64<<12));
    write_reg(RCTL,2|(1<<15)|(1<<26));
    write_reg(IMC,~0u);
    (void)read_reg(ICR);
    COPY(net.device,pcie?"Intel 82574L":"Intel PRO/1000");
    return true;
}
static bool probe(Pci *d){
    if(d->vendor!=0x8086)return false;
    switch(d->device){
        case 0x10d3:case 0x100e:case 0x100f:case 0x1010:case 0x1011:case 0x1004:
            return intel_init(d);
    }
    return false;
}
static bool link(void){return (read_reg(STATUS)&2)!=0;}
static int receive(void *frame){
    volatile Rx *q=rx+rd;
    if(!(q->status&1))return 0;
    barrier();
    int n=q->len;
    if(!(q->status&2)||(q->errors&0x97)||n<14||n>1518)n=-1;
    else memcpy(frame,(const void*)q->addr,n);
    q->status=0;
    barrier();
    write_reg(RDT,rd);
    rd=(rd+1)%RX_N;
    return n;
}
static bool transmit(const void *frame,int n){
    volatile Tx *q=tx+wr;
    if(n<14||n>1518||!(q->status&1))return false;
    barrier();
    memcpy((void*)q->addr,frame,n);
    q->len=n;
    q->cmd=1|2|8;
    q->status=0;
    barrier();
    wr=(wr+1)%TX_N;
    write_reg(TDT,wr);
    return true;
}
const Adapter intel_e1000={probe,transmit,receive,link};
