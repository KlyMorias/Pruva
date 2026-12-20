/* The synchronous installer requires a device with explicit flush support.
 * The queue always owns its bounce buffer, even after a device timeout. */
#include "virtio.h"
#include "storage.h"
enum { READ_ONLY=1<<5, BLK_SIZE=1<<6, FLUSH=1<<9, IN=0, OUT=1, DO_FLUSH=4 };
typedef struct {
    VirtDevice dev;
    VirtQueue q;
    struct {u32 command,reserved;u64 lba;} request;
    volatile u8 status;
    u8 *buf;
    bool readonly;
} Block;
static bool command(Block *b,u32 code,u64 lba,u32 n,void *buf){
    VirtQueue *q=&b->q;
    if(b->dev.failed||n>IO_SECTORS||(b->readonly&&code!=IN))return false;
    u32 bytes=n*512;
    b->request.command=code;b->request.lba=lba;b->status=0xff;
    if(code==OUT)memcpy(b->buf,buf,bytes);
    q->desc[0]=(VirtDesc){(u64)&b->request,16,VQ_NEXT,n?1:2};
    if(n)q->desc[1]=(VirtDesc){(u64)b->buf,bytes,VQ_NEXT|(code==IN?VQ_WRITE:0),2};
    q->desc[2]=(VirtDesc){(u64)&b->status,1,VQ_WRITE,0};
    virt_offer(q,0);virt_kick(q);
    u64 until=millis()+3000;
    VirtUsed used;
    for(;;){
        int ready=virt_receive(&b->dev,q,&used);
        if(ready==1)break;
        if(ready<0||millis()>=until){virt_disable(&b->dev);return false;}
        relax();
    }
    barrier();
    if(used.id||b->status!=0||used.len!=(code==IN?bytes+1:1))return false;
    if(code==IN)memcpy(buf,b->buf,bytes);
    return true;
}
static bool transfer(void *b,u64 lba,u32 n,void *buf,bool wr){return command(b,wr?OUT:IN,lba,n,buf);}
static bool flush(void *b){return command(b,DO_FLUSH,0,0,NULL);}
void virtio_block_detect(Pci *p){
    if(drive_count>=MAX_DRIVES||p->vendor!=0x1af4||(p->device!=0x1001&&p->device!=0x1042))return;
    Block *b=alloc(sizeof *b,64);
    if(!virt_start(p,&b->dev,FLUSH,READ_ONLY|BLK_SIZE,8))return;
    volatile u32 *cfg=(volatile u32*)b->dev.device;
    u8 generation=b->dev.cfg->generation;
    bool declared=b->dev.features&BLK_SIZE;
    u32 bytes=declared?(b->dev.device_size>=24?cfg[5]:0):512;
    if((b->dev.features&READ_ONLY)||(bytes!=512&&bytes!=4096)){
        logf_("VirtIO disk skipped: read-only or unsupported block size\n");
        virt_disable(&b->dev);return;
    }
    u64 sectors=cfg[0]|(u64)cfg[1]<<32;
    if(generation!=b->dev.cfg->generation||!sectors||sectors%(bytes/512)||!virt_queue(&b->dev,&b->q,0,16)){
        virt_disable(&b->dev);return;
    }
    b->buf=alloc(IO_SECTORS*512,4096);
    if(!virt_ready(&b->dev)){virt_disable(&b->dev);return;}
    Drive d={.model="VirtIO Block",.bus="VirtIO",.ctx=b,.sectors=sectors,.logical_bytes=bytes,.transfer=transfer,.flush=flush};
    FMT(d.serial,"PCI-%02x:%02x.%x",p->bus,p->slot,p->func);
    drive_add(&d);
}
