/* Host-side USB target. The guest driver sends real SCSI CDBs, including
 * for a sparse logical disk above the READ(10) address boundary. */
#include "usb_storage.h"
#include "exchange.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
static struct {
    u8 *image;
    u32 block;
    u64 last;
    bool failed,large;
    int reads;
} disk;
static u64 be(const u8 *p,int n){
    u64 value=0;
    while(n--)value=(value<<8)+*p++;
    return value;
}
static void put(u8 *p,int n,u64 v){
    while(n){p[--n]=v;v>>=8;}
}
void *usb_bulk_port(int i){return i?NULL:&disk;}
void *classic_bulk_port(int i){(void)i;return NULL;}
void logf_(const char *spec,...){(void)spec;}
void delay_us(u32 time){(void)time;}
bool usb_bulk_read(void *ctx,const u8 *cmd,int len,void *p,u32 bytes){
    assert(ctx==&disk&&bytes<=65536);
    if(disk.failed)return false;
    u8 *dest=p;
    if(p)memset(dest,0,bytes);
    switch(cmd[0]){
        case 0x12:
            assert(len==6&&bytes==36);
            memcpy(dest+8,"USB DISK",8);return true;
        case 0:assert(len==6&&!bytes&&!dest);return true;
        case 0x25:
            assert(len==10&&bytes==8);
            put(dest,4,disk.last>UINT32_MAX?UINT32_MAX:disk.last);
            put(dest+4,4,disk.block);return true;
        case 0x9e:
            assert(cmd[1]==16&&len==16&&bytes==32&&disk.last>=UINT32_MAX);
            put(dest,8,disk.last);put(dest+8,4,disk.block);return true;
        case 0x28:case 0x88:{
            bool ext=cmd[0]==0x88;
            assert(len==(ext?16:10));
            u64 pos=be(cmd+2,ext?8:4);
            u32 count=be(cmd+(ext?10:7),ext?4:2);
            assert(count&&pos+count-1<=disk.last&&bytes==disk.block*count);
            if(ext)disk.large=true;
            disk.reads++;
            if(disk.image)memcpy(dest,disk.image+pos*disk.block,bytes);
            else for(u32 i=0;i<bytes;i++)dest[i]=(pos*disk.block+i)%251;
            return true;
        }
        default:assert(!"unexpected USB operation");
    }
    return false;
}
/* ATA IDENTIFY always returns 256 words, even on a 4096-byte drive. */
static void identify(void){
    Drive d={0};
    u16 id[256]={0};
    assert(!ata_identity(&d,id));
    id[49]=1<<9;
    assert(!ata_identity(&d,id));
    id[60]=7;id[61]=2;
    id[27]=0x4142;id[10]=0x4344;
    assert(ata_identity(&d,id)&&d.sectors==131079&&d.logical_bytes==512);
    assert(!strcmp(d.model,"AB")&&!strcmp(d.serial,"CD"));
    id[83]=1<<10;id[100]=0x55;id[102]=2;
    u64 count=0x200000055ull;
    id[106]=0x6003; /* 512e: eight logical sectors per physical sector */
    assert(ata_identity(&d,id)&&d.sectors==count&&d.logical_bytes==512);
    id[106]=0x5000;id[117]=2048;
    assert(ata_identity(&d,id)&&d.sectors==8*count&&d.logical_bytes==4096);
    id[118]=1;assert(!ata_identity(&d,id));
    id[118]=0;id[117]=1024;assert(!ata_identity(&d,id));
    id[117]=0;assert(!ata_identity(&d,id));
    id[106]=0xffff; /* validity marker absent, must ignore words 117 and 118 */
    assert(ata_identity(&d,id)&&d.sectors==count&&d.logical_bytes==512);
    id[103]=1;assert(!ata_identity(&d,id));
    id[103]=0;id[0]=0x8000;assert(!ata_identity(&d,id));
    puts("PASS ATA IDENTIFY LBA28, LBA48, 512n, 512e, 4Kn, invalid sizes and ATAPI exclusion");
}
static void transfers(void){
    u8 buf[512*133+2];
    disk.last=UINT32_MAX+19ull;
    for(int size=512;size<=4096;size*=2){
        disk.block=size;disk.large=false;
        removable_probe();
        Drive *d=removable;
        assert(removable_count==1&&!d->flush&&d->logical_bytes==(unsigned)size);
        assert(d->sectors==(disk.last+1)*(size/512));
        for(int i=0;i<400;i++){
            u32 n=1+rand()%133;
            u64 lba=i&1?d->sectors-n-rand()%8:(u64)(rand()%4096);
            buf[0]=buf[n*512+1]=0xaa;
            assert(disk_read(d,lba,n,buf+1));
            for(u32 j=0;j<n*512;j++)assert(buf[j+1]==(lba*512+j)%251);
            assert(buf[0]==0xaa&&buf[n*512+1]==0xaa);
        }
        assert(disk.large);
        int calls=disk.reads;
        assert(!d->transfer(d->ctx,0,1,buf,true));
        assert(!d->transfer(d->ctx,d->sectors-1,2,buf,false));
        assert(!d->transfer(d->ctx,UINT64_MAX,2,buf,false));
        assert(!d->transfer(d->ctx,0,129,buf,false));
        assert(disk.reads==calls);
        disk.failed=true;assert(!disk_read(d,0,1,buf));disk.failed=false;
    }
    int wrong[]={0,256,520,1000,8192};
    for(int i=0;i<COUNT(wrong);i++){
        disk.block=wrong[i];removable_probe();assert(!removable_count);
    }
    disk.block=4096;disk.last=UINT64_MAX;removable_probe();
    assert(!removable_count);
    puts("PASS SCSI 512..4096, 1600 cross-block reads, READ(16), range checks, media errors, read-only");
}
static void filesystem(const char *name,u32 width,int bits){
    int fd=open(name,O_RDONLY);assert(fd>=0);
    struct stat info;assert(!fstat(fd,&info));
    disk.image=mmap(NULL,info.st_size,PROT_READ|PROT_WRITE,MAP_PRIVATE,fd,0);
    assert(disk.image!=MAP_FAILED);
    disk.block=width;disk.last=info.st_size/width-1;
    removable_probe();assert(removable_count==1);
    Fat v;bool truncated=false;
    FatItem item[8];
    assert(fat_find(&v,removable)&&v.bits==bits);
    assert(fat_list(&v,NULL,item,8,&truncated)==1&&!truncated);
    assert(!strcmp(item->name,"İzmir Körfezi.bin")&&item->bytes==739071);
    u8 *out=malloc(item->bytes+2);
    assert(out);out[0]=out[item->bytes+1]=0x7b;
    FatStream stream;
    assert(fat_stream_begin(&stream,&v,item));
    while(stream.left){
        unsigned bytes=min(1+rand()%133111,stream.left);
        assert(fat_stream_read(&stream,out+1+item->bytes-stream.left,bytes));
    }
    assert(out[0]==0x7b&&out[item->bytes+1]==0x7b);
    for(u32 i=0;i<item->bytes;i++)assert(out[i+1]==i%251);
    assert(!fat_stream_read(&stream,out,1));
    free(out);
    if(!memcmp(disk.image+width,"EFI PART",8)){
        disk.image[2*width+56]^=0x10;
        assert(!fat_find(&v,removable));
        disk.image[2*width+56]^=0x10;
        disk.image[width+88]^=0x11;
        assert(!fat_find(&v,removable));
    }
    munmap(disk.image,info.st_size);disk.image=NULL;close(fd);
    printf("PASS %s, FAT%d, %u-byte sectors, partial clusters and UTF-16 long names\n",name,bits,width);
}
int main(int argc,char **argv){
    assert((argc-1)%3==0);
    identify();
    transfers();
    for(int k=1;k<argc;k+=3)filesystem(argv[k],atoi(argv[k+1]),atoi(argv[k+2]));
}
