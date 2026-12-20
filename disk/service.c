/* Boot-file maintenance on an explicitly selected Pruva installation.
 * The running system can only replace a damaged peer from its own boot
 * disk. Changing a working version requires booting trusted live media.
 * For each copy, write an invalid header, flush, write the body, flush,
 * verify the full file, and publish the checked header last. At every
 * interruption one previously verified bootable slot is left untouched.
 * CRC detects damage. It is not a digital signature. */
#include "service.h"
#include "io_private.h"
#include "fs.h"

enum { CHUNK=1024, LIVE=2 };
Service service;
static struct {
    Drive *disk;
    u64 sectors;
    DiskPlan plan;
    u32 starts[2];
    u8 id[16];
    Payload head[3];
    u8 *buf;
    u32 current,offset,crc;
    bool match[2];
    int count,part;
    struct { int from,to; } copy[2];
} work;

bool service_writing(void){return service.phase==SRV_WRITE||service.phase==SRV_VERIFY;}
static void release(void){
    if(work.buf){page_release(work.buf);work.buf=NULL;}
}
bool service_close(void){
    if(service_writing())return false;
    release();
    memset(&work,0,sizeof work);
    service=(Service){0};
    return true;
}
static bool fail(const char *reason){
    release();service.phase=SRV_ERROR;service.error=reason;service.actions=0;
    logf_("Service: stopped %s\n",reason);
    return false;
}
static bool io_fail(void){return fail("Disk işlemi doğrulanamadı. Disk bağlantısını kontrol et.");}
static bool change(void){return fail("Disk kimliği veya sistem dosyaları değişti. İşlem durduruldu.");}
static bool marked(Drive *d,u8 id[16]){
    u8 sector[512];
    u32 marker;
    if(!d||!valid_plan(disk_plan(d))||!disk_read(d,disk_plan(d).bios,1,sector))return false;
    memcpy(&marker,sector+BOOT_MARK_OFF,4);
    if(marker!=BOOT_MARK)return false;
    memcpy(id,sector+32,16);
    return (id[7]&0xf0)==0x40&&(id[8]&0xc0)==0x80;
}
bool service_present(int i){
    u8 id[16];
    return i>=0&&i<drive_count&&marked(drives+i,id)&&disk_tables(drives+i,id,false);
}
static bool identity(void){
    u8 id[16];
    Drive *d=work.disk;
    if(service.index<0||service.index>=drive_count||d!=drives+service.index||
       !d->flush||d->sectors!=work.sectors||disk_plan(d).unit!=work.plan.unit||!marked(d,id)||memcmp(id,work.id,16))return false;
    if(service.online)
        return d==volume&&!fs_locked&&!fs_failed&&payload->installed&&
            !memcmp(id,payload->uuid,16)&&((payload->installed==2)==fs_encrypted);
    return !volume&&!payload->installed&&!fs_locked&&!fs_failed;
}
static bool geometry(void){
    if(!identity()||!disk_tables(work.disk,work.id,false))return false;
    for(int i=0;i<drive_count;i++){
        if(i==service.index||drives[i].sectors<DISK_MIN)continue;
        u8 sector[512];
        if(!disk_read(drives+i,disk_plan(drives+i).unit,1,sector))return false;
        if(!memcmp(sector,"EFI PART",8)&&!memcmp(sector+56,work.id,16))return false;
    }
    u8 *data=page_acquire(SYSTEM_FRONT*2);
    if(!data)return false;
    bool ok=disk_read(work.disk,ESP_LBA,work.plan.system-ESP_LBA,data)&&
            system_directory(data,data+SYSTEM_FRONT,work.id,work.plan);
    page_release(data);
    return ok;
}
/* A live update can change the kernel, applications and resources. A
 * different boot protocol or set of notices requires new media support. */
static bool compatible(void){
    const u8 *src=(const u8*)payload;
    u8 stage[STAGE_BYTES]={0},mbr[512],expect[440]={0};
    if(work.plan.unit==1){
        memcpy(stage,src+payload->bios,sizeof stage);
        memcpy(expect,src+payload->mbr,sizeof expect);
    }
    memcpy(stage+32,work.id,16);
    u32 magic=BOOT_MARK;
    memcpy(stage+BOOT_MARK_OFF,&magic,4);
    u32 app=work.plan.system+2*SYSTEM_SECTORS;
    u32 notices=app+align_up(payload->ebytes/512,work.plan.unit);
    return disk_read(work.disk,0,1,mbr)&&!memcmp(mbr,expect,440)&&
           volume_verify(work.disk,work.plan.bios,STAGE_BYTES/512,stage)&&
           volume_verify(work.disk,app,payload->ebytes/512,src+payload->efi)&&
           volume_verify(work.disk,notices,(payload->mbr-payload->notices)/512,src+payload->notices);
}
static bool valid_slot(const Payload *h){
    return payload_shape(h)&&(h->installed==1||h->installed==2)&&!memcmp(h->uuid,work.id,16);
}
static bool same_body(const Payload *a,const Payload *b){
    /* Installation mode, disk identity and header CRC differ on live media. */
    return !memcmp(a,b,offsetof(Payload,installed))&&a->version==b->version&&
        a->notices==b->notices&&a->notice_bytes==b->notice_bytes&&a->checksum==b->checksum;
}
bool service_scan(int index){
    if(!service_close())return false;
    service=(Service){.index=index,.phase=SRV_CHECK,.online=payload->installed!=0};
    if(index<0||index>=drive_count)return fail("Uygun bir kurulum diski bulunamadı.");
    work.disk=drives+index;work.sectors=work.disk->sectors;
    work.plan=disk_plan(work.disk);
    work.starts[0]=work.plan.system;work.starts[1]=work.plan.system+SYSTEM_SECTORS;
    if(!marked(work.disk,work.id)||!geometry())return fail("Disk veya bölüm düzeni doğrulanamadı. Diske yazılmadı.");
    if(!payload_ok(payload))return fail("Çalışan sistemin bütünlük denetimi başarısız oldu.");
    work.buf=page_acquire(CHUNK*512);
    if(!work.buf)return fail("Doğrulama için yeterli bellek yok.");
    for(int i=0;i<2;i++){
        Payload *h=&work.head[i];
        if(!disk_read(work.disk,work.starts[i],1,h))return io_fail();
        if(valid_header(h)&&!valid_slot(h))return change();
        work.match[i]=same_body(h,payload);
        if(valid_slot(h))service.build[i]=h->checksum;
    }
    service.loader_match=compatible();
    work.head[LIVE]=*payload;work.offset=1;
    logf_("Service: checking disk=%d online=%d\n",index,service.online);
    return true;
}

static void ready(void){
    release();
    if(!service.good[0]&&!service.good[1]){fail("İki kopya da bozuk. Hiçbir dosya değiştirilmedi.");return;}
    Payload *first=&work.head[0],*second=&work.head[1];
    if(service.good[0]&&service.good[1]&&first->installed!=second->installed){change();return;}
    if(service.online){
        int active=!!boot->recovery;
        if(!service.good[active]||!work.match[active]||
           memcmp(&work.head[active],payload,sizeof *payload)){change();return;}
    }
    service.same=service.good[0]&&service.good[1]&&same_body(first,second);
    if(!service.good[0]||!service.good[1])service.actions|=REPAIR_COPY;
    if(!service.online){
        if(service.good[0]&&service.good[1]&&!service.same)service.actions|=ROLL_BACK;
        if(service.loader_match&&(!service.good[0]||!work.match[0])&&
           (service.good[0]||!work.match[1]))service.actions|=INSTALL_UPDATE;
    }
    service.phase=SRV_READY;service.percent=100;
    logf_("Service: ready primary=%d backup=%d actions=%u\n",service.good[0],service.good[1],service.actions);
}
static void scan_chunk(void){
    u32 i=work.current;
    Payload *h=&work.head[i];
    if(valid_slot(h)){
        u32 n=min(CHUNK,h->size/512-work.offset);
        if(!disk_read(work.disk,work.starts[i]+work.offset,n,work.buf)){io_fail();return;}
        if(work.match[i]&&memcmp(work.buf,(const u8*)payload+work.offset*512,n*512))work.match[i]=false;
        work.crc=crc32_more(work.crc,work.buf,n*512);
        work.offset+=n;
        service.percent=i*50+work.offset*50/(h->size/512);
        if(work.offset<h->size/512)return;
        service.good[i]=work.crc==h->checksum;
    }
    service.checked[i]=true;
    work.offset=1;work.crc=0;
    if(++work.current==2)ready();
}

static bool headers(void){
    for(int i=0;i<2;i++)
        if(!volume_verify(work.disk,work.starts[i],1,&work.head[i]))return false;
    return true;
}
static void plan(int src,int dst){
    work.copy[work.count].from=src;
    work.copy[work.count++].to=dst;
}
bool service_start(unsigned action,bool confirmed){
    if(!confirmed||service.phase!=SRV_READY||!(service.actions&action)||
       (action!=REPAIR_COPY&&action!=INSTALL_UPDATE&&action!=ROLL_BACK))return false;
    if(!geometry()||!headers())return change();
    int good=service.good[0]?0:1;
    if(action==REPAIR_COPY)plan(good,good^1);
    else if(action==ROLL_BACK)plan(1,0);
    else{
        if(!compatible()||!payload_ok(payload))return change();
        Payload *h=&work.head[LIVE];
        h->installed=work.head[good].installed;
        memcpy(h->uuid,work.id,16);
        h->head_crc=crc32(h,offsetof(Payload,head_crc));
        if(service.good[0]&&!service.same)plan(0,1);
        plan(LIVE,0);
    }
    work.buf=page_acquire(CHUNK*512);
    if(!work.buf)return fail("Yeterli bellek yok. Hiçbir dosya değiştirilmedi.");
    work.offset=0;
    service.phase=SRV_WRITE;service.operation=action;service.percent=0;service.actions=0;
    logf_("Service: approved action=%u copies=%d\n",action,work.count);
    return true;
}
static bool copy_chunk(void){
    int src=work.copy[work.part].from,dst=work.copy[work.part].to;
    Payload *h=&work.head[src];
    Drive *d=work.disk;
    if(!identity()||!valid_slot(h)||src==dst)return false;
    if(!work.offset){
        if(!geometry()||!headers())return false;
        Payload blank={0};
        if(!volume_write(d,work.starts[dst],1,&blank)||!disk_flush(d)||
           !volume_verify(d,work.starts[dst],1,&blank))return false;
        work.head[dst]=blank;
        service.good[dst]=false;
        work.offset=1;
        return true;
    }
    int n=min(CHUNK,SYSTEM_SECTORS-work.offset);
    int used=clamp((int)(h->size/512)-(int)work.offset,0,n);
    if(used){
        if(src==LIVE)memcpy(work.buf,(const u8*)payload+work.offset*512,used*512);
        else if(!disk_read(d,work.starts[src]+work.offset,used,work.buf))return false;
    }
    if(used<n)memset(work.buf+used*512,0,(n-used)*512);
    bool checking=service.phase==SRV_VERIFY;
    if(checking){
        if(!volume_verify(d,work.starts[dst]+work.offset,n,work.buf))return false;
    }else if(!volume_write(d,work.starts[dst]+work.offset,n,work.buf))return false;
    work.crc=crc32_more(work.crc,work.buf,used*512);
    work.offset+=n;
    service.percent=(work.part*100+checking*50+50*work.offset/SYSTEM_SECTORS)/work.count;
    if(work.offset<SYSTEM_SECTORS)return true;
    if(work.crc!=h->checksum)return false;
    work.crc=0;
    if(!checking){
        if(!disk_flush(d))return false;
        service.phase=SRV_VERIFY;work.offset=1;
        return true;
    }
    if(!geometry()||!headers()||!volume_write(d,work.starts[dst],1,h)||!disk_flush(d)||
       !volume_verify(d,work.starts[dst],1,h))return false;
    work.head[dst]=*h;
    service.good[dst]=true;service.build[dst]=h->checksum;
    work.offset=0;
    if(++work.part<work.count)service.phase=SRV_WRITE;
    else{
        release();
        service.same=same_body(&work.head[0],&work.head[1]);
        service.phase=SRV_DONE;service.percent=100;
        logf_("Service: complete action=%u primary=%x backup=%x\n",service.operation,service.build[0],service.build[1]);
    }
    return true;
}
void service_step(void){
    if(service.phase==SRV_CHECK)scan_chunk();
    else if(service_writing()&&!copy_chunk())io_fail();
}
