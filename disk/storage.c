#include "io_private.h"
Drive drives[MAX_DRIVES];
int drive_count;
static u8 scratch[IO_SECTORS*512] ALIGN(4096);
/* The drivers only see complete native blocks. Reads and writes are
 * serialized by the kernel. Keep the partial block separate from the
 * shared verification scratch space, which may itself be the caller. */
static u8 partial[4096] ALIGN(4096);
static bool rw(Drive *d,u64 lba,u32 count,void *buf,bool write) {
    if(!d||!buf||!d->transfer||lba>=d->sectors||count>d->sectors-lba)return false;
    u32 unit=d->logical_bytes?d->logical_bytes/512:1;
    if(!unit||unit>8||(unit&(unit-1))||d->sectors%unit||
       (d->logical_bytes&&d->logical_bytes%512))return false;
    u8 *p=buf;
    while(count){
        u32 skip=lba%unit;
        u32 n=count>IO_SECTORS?IO_SECTORS:count;
        if(skip||n<unit){
            u64 block=lba-skip;
            if(n>unit-skip)n=unit-skip;
            if(!d->transfer(d->ctx,block,unit,partial,false))goto fail;
            if(write){
                memcpy(partial+skip*512,p,n*512);
                if(!d->transfer(d->ctx,block,unit,partial,true))goto fail;
            }else memcpy(p,partial+skip*512,n*512);
        }else{
            n-=n%unit;
            if(!d->transfer(d->ctx,lba,n,p,write))goto fail;
        }
        p+=n*512;lba+=n;count-=n;
    }
    return true;
fail:
    logf_("Disk IO error %s sector=%lu remaining=%u write=%d\n",d->bus,lba,count,write);
    return false;
}
bool disk_read(Drive *d,u64 lba,u32 count,void *data){return rw(d,lba,count,data,false);}
bool volume_write(Drive *d,u64 lba,u32 count,const void *data){return rw(d,lba,count,(void*)data,true);}
bool disk_flush(Drive *d){return d&&d->flush&&d->flush(d->ctx);}
static bool iszero(const u8 *p,int n){
    const u64 *q=(const u64*)p;
    u64 acc=0;
    for(int i=0;i<n/8;i++)acc|=q[i];
    return !acc;
}
bool disk_empty_range(Drive *d,u64 lba,u32 count){
    while(count){
        int n=min(IO_SECTORS,count);
        if(!disk_read(d,lba,n,scratch)||!iszero(scratch,n*512))return false;
        lba+=n;count-=n;
    }
    return true;
}
bool volume_verify(Drive *d,u64 lba,u32 count,const void *data){
    const u8 *p=data;
    while(count){
        int n=min(IO_SECTORS,count);
        if(!disk_read(d,lba,n,scratch)||memcmp(p,scratch,n*512))return false;
        p+=n*512;lba+=n;count-=n;
    }
    return true;
}
bool disk_probe_blank(Drive *d){
    return d&&d->flush&&valid_plan(disk_plan(d))&&disk_empty_range(d,0,64)&&disk_empty_range(d,d->sectors-64,64);
}
bool disk_tables(Drive *d,const u8 uuid[16],bool before_mbr){
    _Static_assert(IO_SECTORS>=64+3*MAX_UNIT,"GPT scratch storage");
    if(!d||!uuid)return false;
    DiskPlan plan=disk_plan(d);
    if(!valid_plan(plan))return false;
    u8 *tail=scratch+plan.bios*512,*header=scratch+plan.unit*512;
    if(!disk_read(d,0,plan.bios,scratch)||memcmp(header,"EFI PART",8)||
       memcmp(header+56,uuid,16)||!disk_read(d,d->sectors-plan.tail,plan.tail,tail)||
       !gpt_matches(scratch,tail,uuid,plan,before_mbr))return false;
    unsigned count=layout_profiles(scratch,plan);
    if(d->profiles&&d->profiles!=count)return false;
    d->profiles=count;
    return true;
}
bool disk_partitioned(Drive *d,const u8 uuid[16],bool before_mbr){
    if(!disk_tables(d,uuid,before_mbr))return false;
    Payload h;
    u64 system=disk_plan(d).system;
    if(!before_mbr&&boot&&boot->recovery){
        if(!payload||!payload->installed||memcmp(uuid,payload->uuid,16))return false;
        system+=SYSTEM_SECTORS;
    }
    return disk_read(d,system,1,&h)&&valid_header(&h)&&
           (h.installed==1||h.installed==2)&&!memcmp(h.uuid,uuid,16);
}
bool disk_existing(Drive *d,const u8 uuid[16]){
    return disk_partitioned(d,uuid,false);
}
void disk_capacity(char *s,int cap,u64 sectors){
    if(sectors<(1ul<<21))fmt(s,cap,"%lu MiB",sectors>>11);
    else if(sectors<(1ul<<31))fmt(s,cap,"%lu,%lu GiB",sectors>>21,((sectors&0x1fffff)*10)>>21);
    else fmt(s,cap,"%lu,%lu TiB",sectors>>31,((sectors&0x7fffffff)*10)>>31);
}
void drive_add(const Drive *d){
    if(drive_count==MAX_DRIVES||!d->sectors||!disk_plan(d).unit)return;
    drives[drive_count]=*d;
    logf_("Drive %d: %s %s sectors=%lu block=%u\n",drive_count,d->bus,d->model,d->sectors,d->logical_bytes?d->logical_bytes:512);
    drive_count++;
}
#ifndef HOSTED
void storage_init(void) {
    for(int i=0;i<pci_count;i++){
        Pci *p=&pci[i];
        if(p->cl!=1)continue;
        if(p->vendor==0x1af4){virtio_block_detect(p);continue;}
        if(p->sub==1)ata_detect(p);
        if(p->sub==6&&p->pi==1)ahci_detect(p);
        if(p->sub==8&&p->pi==2)nvme_detect(p);
    }
    logf_("Storage: %d disk(s)\n",drive_count);
}
#endif
