/* Read-only SCSI transparent commands on USB Mass Storage Bulk-Only.
 * Removable devices deliberately have neither a flush nor a write path. */
#include "usb_storage.h"
Drive removable[USB_DISKS];
int removable_count;
static u64 be(const u8 *s,int n){
    u64 v=0;
    while(n--)v=v<<8|*s++;
    return v;
}
static void store_be(u8 *s,int n,u64 x){while(n){s[--n]=x;x>>=8;}}
typedef struct {
    void *port;
    u32 ratio;
    u64 sectors;
} Media;
static Media units[2*USB_DISKS];

static bool command(Media *m,u64 block,u32 n,void *dest){
    u8 c[16]={0};
    bool ext=block>0x100000000ull-n;
    c[0]=ext?0x88:0x28;
    store_be(c+2,ext?8:4,block);
    store_be(c+(ext?10:7),ext?4:2,n);
    return usb_bulk_read(m->port,c,ext?16:10,dest,n*m->ratio*512);
}
/* Block-size translation is deliberately read-only. Handle misaligned
 * metadata and tail fragments in private scratch space. Never carry a
 * cached block over to a subsequent read or a reconnected drive. */
static bool read_blocks(void *ctx,u64 lba,u32 count,void *buf,bool write){
    Media *m=ctx;
    if(write||!m||!m->port||!m->ratio||!buf||!count||count>IO_SECTORS||
       lba>=m->sectors||count>m->sectors-lba)return false;
    u8 *dest=buf;
    while(count){
        u64 block=lba/m->ratio;
        u32 offset=lba%m->ratio,n;
        if(offset||count<m->ratio){
            u8 partial[4096];
            if(!command(m,block,1,partial))return false;
            n=min(count,m->ratio-offset);
            memcpy(dest,partial+offset*512,n*512);
        }else{
            u32 whole=count/m->ratio;
            if(!command(m,block,whole,dest))return false;
            n=whole*m->ratio;
        }
        lba+=n;count-=n;dest+=n*512;
    }
    return true;
}
static bool capacity(void *p,Drive *d){
    u8 out[36],inquiry[]={0x12,0,0,0,36,0};
    if(!usb_bulk_read(p,inquiry,6,out,sizeof out)||(out[0]&31)!=0)return false;
    int n=0;
    for(int i=8;i<32;i++){
        if(out[i]<32||out[i]>126)continue;
        if(out[i]==' '&&(!n||d->model[n-1]==' '))continue;
        d->model[n++]=out[i];
    }
    while(n&&d->model[n-1]==' ')n--;
    d->model[n]=0;
    if(!n)COPY(d->model,"USB");
    u8 test[6]={0},sense[]={3,0,0,0,18,0};
    for(int i=0;i<4;i++){
        if(usb_bulk_read(p,test,6,NULL,0))break;
        if(!usb_bulk_read(p,sense,6,out,18)||i==3)return false;
        delay_us(10000);
    }
    u8 rc[10]={0x25};
    if(!usb_bulk_read(p,rc,10,out,8))return false;
    u32 bytes=be(out+4,4);
    if(bytes<512||bytes>4096||(bytes&(bytes-1)))return false;
    u64 last=be(out,4);
    if(last==0xffffffff){
        u8 rc16[16]={0x9e,0x10,[13]=32};
        if(!usb_bulk_read(p,rc16,16,out,32)||be(out+8,4)!=bytes)return false;
        last=be(out,8);
    }
    u32 ratio=bytes/512;
    if(last>=UINT64_MAX/bytes)return false;
    d->logical_bytes=bytes;
    d->sectors=(last+1)*ratio;
    Media *m=d->ctx;
    *m=(Media){p,ratio,d->sectors};
    return d->sectors>=8;
}
void removable_probe(void){
    removable_count=0;
    memset(removable,0,sizeof removable);
    memset(units,0,sizeof units);
    for(int i=0;i<2*USB_DISKS&&removable_count<USB_DISKS;i++){
        void *p=i<USB_DISKS?usb_bulk_port(i):classic_bulk_port(i-USB_DISKS);
        if(!p)continue;
        Drive d={.bus="USB",.ctx=units+i,.transfer=read_blocks};
        if(!capacity(p,&d)){logf_("USB media %d unavailable or unsupported block size\n",i);continue;}
        removable[removable_count++]=d;
        logf_("USB removable: %s sectors=%lu read-only block=%u\n",d.model,d.sectors,d.logical_bytes);
    }
}
