/* Fault injection into a RAM block device. Never opens a host disk device. */
#include "setup.h"
#include "service.h"
#include "../disk/appdata_private.h"
#include "../disk/io_private.h"
#include "archive.h"
#include "exchange.h"
#include "backup.h"
#include "password.h"
#include "care.h"
#include "download.h"
#include "../disk/store.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static BootInfo info;
BootInfo *boot=&info;
const Payload *payload;
static u8 *device,*media;
static int writes,skip_write,flushes,skip_flush;
static bool bad_read;
static u64 clock_ms;

u64 millis(void){return clock_ms;}
void *alloc(size_t n,size_t a){
    void *p=NULL;assert(!posix_memalign(&p,a,n));memset(p,0,n);return p;
}
u32 random32(void){return rand();}
static bool rng_error;
bool hardware_entropy(void *dst,int n){
    if(rng_error)return false;
    for(int i=0;i<n;i++)((u8*)dst)[i]=rand();
    return true;
}
Date get_date(int off){(void)off;return (Date){2026,12,18,18,0,0};}
void logf_(const char *f,...){(void)f;}
static bool transfer(void *d,u64 lba,u32 n,void *buf,bool write){
    assert(d==device&&n&&n<=IO_SECTORS&&lba+n<=drives[0].sectors);
    if(drives[0].logical_bytes==4096)assert(lba%8==0&&n%8==0);
    if(write){
        if(++writes==skip_write)return false;
        memcpy(device+512*lba,buf,512*n);
    }else{
        if(bad_read)return false;
        memcpy(buf,device+512*lba,512*n);
    }
    return true;
}
static bool flush(void *d){assert(d==device);return ++flushes!=skip_flush;}
static void step(void){
    int watchdog=0;
    while(job.phase>INST_OFF&&job.phase<INST_DONE){
        install_step();assert(++watchdog<1000);
    }
}
static void check_install(void){
    prefs=(Preferences){.name="Deniz",.timezone=180,.speed=10,.light=100,.show_desktop=1};
    assert(!install_start(0,prefs,false));
    assert(!install_start(-1,prefs,true));
    bad_read=true;assert(!install_start(0,prefs,true));bad_read=false;
    assert(install_start(0,prefs,true));install_step();
    assert(job.phase==INST_SCAN&&writes==0);
    install_cancel();install_step();assert(job.phase==INST_OFF&&!writes);
    device[91<<20]=1;
    assert(install_start(0,prefs,true));step();
    assert(job.phase==INST_ERROR&&writes==0&&device[91<<20]==1);
    device[91<<20]=0;install_cancel();
    assert(install_start(0,prefs,true));step();
    assert(job.phase==INST_DONE&&job.percent==100&&writes>0);
    payload=(const Payload*)(device+SYS_LBA*512);
    assert(payload->installed&&payload_ok(payload));
    assert(disk_existing(drives,payload->uuid));
    fs_init();
    assert(fs_generation==2&&volume==drives&&volume_slot==1&&!fs_recovered);
    assert(!strcmp(prefs.name,"Deniz")&&!install_start(0,prefs,true));
    puts("Installer: explicit approval, I/O error, cancellation, full zero scan, GPT reread: PASS");
}
static void check_layout(void){
    u64 tail=(drives[0].sectors-TAIL_SECTORS)*512;
    u64 faults[]={446,450,454,510,512+8,512+12,512+40,1024+27,
                  SYS_LBA*512+12,tail+12,tail+16384+16,tail+16384+56};
    writes=0;
    for(int i=0;i<COUNT(faults);i++){
        u8 *p=device+faults[i];
        *p^=1;fs_change();
        assert(!disk_existing(drives,payload->uuid)&&!fs_save()&&!writes);
        fs_init();assert(!volume&&fs_failed&&!writes);
        *p^=1;fs_init();assert(volume==drives&&!fs_failed&&!writes);
    }
    /* Even a correctly checksummed table for a different layout is unsafe. */
    u8 *h=device+512,original[512];memcpy(original,h,512);
    h[40]=35;memset(h+16,0,4);
    u32 crc=crc32(h,92);memcpy(h+16,&crc,4);
    assert(!disk_existing(drives,payload->uuid));
    memcpy(h,original,512);
    drives[1]=drives[0];drive_count=2;
    fs_init();assert(!volume&&fs_failed&&!writes);
    drive_count=1;fs_init();assert(volume==drives&&!fs_failed&&!writes);
    puts("Layout: MBR, GPT copies, valid CRC with altered geometry, boot identity, duplicate disks: PASS");
}
static void service_finish(void){
    int n=0;
    while(service.phase==SRV_CHECK||service_writing()){
        service_step();
        assert(++n<1000&&service.percent>=0&&service.percent<=100);
    }
}
static void service_expect(int actions){
    assert(service_scan(0));service_finish();
    assert(service.phase==SRV_READY&&service.actions==(unsigned)actions);
}
static void check_service(void){
    u8 *a=device+SYS_LBA*512,*b=device+BACKUP_LBA*512;
    Payload *primary=(Payload*)a,*backup=(Payload*)b,*live=(Payload*)media;
    u32 original=primary->checksum;
    assert(!memcmp(a,b,MAX_PAYLOAD)&&!service_present(1)&&service_present(0));
    u32 data=crc32(device+DATA_LBA*512,(DISK_MIN-DATA_LBA)*512);
    u32 front=crc32(device,SYS_LBA*512);
    u32 loaders=crc32(device+LOADER_LBA*512,(DATA_LBA-LOADER_LBA)*512);
    writes=0;
    service_expect(0);
    assert(service.same&&service.loader_match&&!service_start(REPAIR_COPY,true));
    assert(service_scan(0));service_step();assert(service_close()&&!writes);
    assert(!service_start(REPAIR_COPY,true));
    u32 faults[]={BIOS_LBA*512+BOOT_MARK_OFF,ESP_LBA*512+44,
        (ESP_LBA+32)*512+28,(ESP_LBA+32+FAT32_SIZE)*512+24,
        (SYS_LBA-3)*512+64+26,(SYS_LBA-3)*512+128+28,(SYS_LBA-1)*512+64+26};
    for(int i=0;i<COUNT(faults);i++){
        device[faults[i]]^=1;
        assert(!service_scan(0)&&service.phase==SRV_ERROR&&!writes);
        device[faults[i]]^=1;
    }
    drives[1]=drives[0];drive_count=2;
    assert(!service_scan(0)&&!writes);
    drive_count=1;
    b[522]^=1;
    service_expect(REPAIR_COPY);
    assert(!service_start(REPAIR_COPY,false)&&!writes);
    assert(!service_start(INSTALL_UPDATE,true)&&!service_start(ROLL_BACK,true)&&!writes);
    b[300]^=1;assert(!service_start(REPAIR_COPY,true)&&!writes);b[300]^=1;
    service_expect(REPAIR_COPY);
    assert(service_start(REPAIR_COPY,true)&&!service_close());
    device[BIOS_LBA*512+34]^=1;service_step();device[BIOS_LBA*512+34]^=1;
    assert(service.phase==SRV_ERROR&&!writes&&!service_writing());
    service_expect(REPAIR_COPY);
    assert(service_start(REPAIR_COPY,true));skip_write=writes+5;
    service_finish();skip_write=0;
    assert(service.phase==SRV_ERROR&&!valid_header(backup)&&payload_ok(primary));
    service_expect(REPAIR_COPY);assert(service_start(REPAIR_COPY,true));
    skip_flush=flushes+2;service_finish();skip_flush=0;
    assert(service.phase==SRV_ERROR&&!valid_header(backup)&&payload_ok(primary));
    service_expect(REPAIR_COPY);assert(service_start(REPAIR_COPY,true));
    while(service.phase==SRV_WRITE)service_step();
    assert(service.phase==SRV_VERIFY&&!valid_header(backup));
    b[514]^=1;service_finish();
    assert(service.phase==SRV_ERROR&&!valid_header(backup));
    service_expect(REPAIR_COPY);assert(service_start(REPAIR_COPY,true));
    service_finish();assert(service.phase==SRV_DONE&&!memcmp(a,b,MAX_PAYLOAD));
    a[8]^=1;info.recovery=1;payload=backup;fs_init();assert(volume==drives);
    service_expect(REPAIR_COPY);assert(service_start(REPAIR_COPY,true));
    service_finish();assert(service.phase==SRV_DONE&&!memcmp(a,b,MAX_PAYLOAD));
    payload=primary;info.recovery=0;fs_init();assert(volume==drives);
    assert(service_close());
    puts("Boot copies: FAT cross-links, identity, duplicates, approval, read-back mismatch, interrupted write and flush, online repair: PASS");

    /* Install two distinct test images from a simulated live boot.
     * Here only a CRC-covered resource is changed, never a real device. */
    payload=live;fs_init();assert(!volume&&!fs_failed);
    service_expect(0);
    assert(!service_start(INSTALL_UPDATE,true));
    for(int i=0;i<2;i++){
        media[live->assets+120+i]^=1;
        live->checksum=crc32(live+1,live->size-512);
        live->head_crc=crc32(live,offsetof(Payload,head_crc));
        service_expect(INSTALL_UPDATE|(i?ROLL_BACK:0));
        assert(!service_start(INSTALL_UPDATE,false)&&service_start(INSTALL_UPDATE,true));
        u32 last=primary->checksum;
        service_finish();
        assert(service.phase==SRV_DONE&&payload_ok(primary)&&payload_ok(backup));
        assert(primary->checksum==live->checksum&&backup->checksum==last);
        assert(!memcmp(primary->uuid,backup->uuid,16)&&primary->installed==1);
    }
    service_expect(ROLL_BACK);
    assert(service_start(ROLL_BACK,true));service_finish();
    assert(service.phase==SRV_DONE&&!memcmp(a,b,MAX_PAYLOAD));
    for(int i=0;i<2;i++)media[live->assets+120+i]^=1;
    live->checksum=crc32(live+1,live->size-512);live->head_crc=crc32(live,offsetof(Payload,head_crc));
    assert(live->checksum==original);
    device[LOADER_LBA*512+45]^=1;service_expect(0);
    assert(!service.loader_match&&!service_start(INSTALL_UPDATE,true));
    device[LOADER_LBA*512+45]^=1;
    service_expect(INSTALL_UPDATE);
    assert(service_start(INSTALL_UPDATE,true));service_finish();
    assert(primary->checksum==original&&service.phase==SRV_DONE);
    b[0]^=1;
    service_expect(REPAIR_COPY);
    assert(service_start(REPAIR_COPY,true));service_finish();
    assert(service.phase==SRV_DONE&&!memcmp(a,b,MAX_PAYLOAD));
    assert(service_close());
    assert(data==crc32(device+DATA_LBA*512,(DISK_MIN-DATA_LBA)*512));
    assert(front==crc32(device,SYS_LBA*512));
    assert(loaders==crc32(device+LOADER_LBA*512,(DATA_LBA-LOADER_LBA)*512));
    payload=primary;fs_init();assert(volume==drives&&!fs_failed);
    puts("Offline maintenance: two updates, previous build retained, rollback, loader compatibility and unchanged user volumes: PASS");
}
static void check_files(void){
    assert(fs_write_event(-1,2026,2,29,"Not")==-1);
    for(int i=0;i<MAX_EVENTS;i++)assert(fs_write_event(-1,2028,2,29,"09:44 Not")==i);
    assert(fs_write_event(-1,2028,2,29,"Yeni")==-1);
    assert(fs_write_event(MAX_EVENTS,2028,2,29,"Yeni")==-1);
    assert(fs_write_event(0,2028,2,28,"Yeni")==-1);
    assert(fs_event(2028,2,29)==0);
    for(int i=0;i<MAX_EVENTS-1;i++)assert(fs_write_event(i,2028,2,29,"")==i);
    assert(fs_event(2028,2,29)==MAX_EVENTS-1);
    int top=fs_create(FS_DOCS,NODE_FOLDER,"Belgelerim");
    int child=fs_create(top,NODE_FOLDER,"Çalışma");
    int id=fs_create(child,NODE_NOTE,"Düşünceler.txt");
    assert(top>0&&child>top&&id>child);
    char text[255];
    assert(fs_path(id,text,sizeof text)&&!strcmp(text,"/Belgeler/Belgelerim/Çalışma/Düşünceler.txt"));
    assert(fs_resolve(id,text)==id&&fs_resolve(top,"Çalışma//./Düşünceler.txt")==id);
    assert(fs_resolve(child,".././../..")==FS_ROOT&&fs_resolve(child,"Düşünceler.txt/")<0);
    assert(fs_resolve(FS_DESK,"/Belgeler/../Masaüstü/")==FS_DESK);
    assert(!fs_path(id,text,8)&&!*text&&fs_path(0,text,2)&&!strcmp(text,"/"));
    int a=fs_create(child,NODE_NOTE,"Rapor"),b=fs_create(child,NODE_NOTE,"RAPOR");
    assert(a>0&&b>0&&fs_resolve(child,"Rapor")==a&&fs_resolve(child,"rapor")<0);
    assert(fs_trash(a)&&fs_remove(a)&&fs_resolve(child,"rapor")==b);
    assert(fs_trash(b)&&fs_remove(b));
    puts("Paths: Turkish, exact + ambiguous spellings, clipboard boundaries and relative names: PASS");
    assert(!fs_move(top,child)&&!fs_move(top,top)&&!fs_trash(FS_DOCS));
    assert(!fs_rename(id,"a/b")&&!fs_remove(id));
    const char *message="Pruva • Türkçe metin";
    assert(fs_write(id,message,strlen(message)));
    assert(fs_trash(top)&&fs_child(FS_TRASH,id)&&fs_restore(top));
    assert(fs_save()&&fs_generation==3);
    fs_init();assert(!fs_recovered&&!strcmp((char*)fs_data(id),message));
    assert(fs_event(2028,2,29)==MAX_EVENTS-1);
    int group[2]={top,id},to[2];
    assert(fs_batch(group,2,FS_DESK,false,to));
    assert(fs_batch(group,1,child,false,to));
    assert(!fs_batch(group,1,FS_DOCS,false,to));
    int sibling=fs_find(FS_DOCS,"Belgelerim (2)");
    assert(sibling==to[0]&&sibling!=top);
    int sub=fs_find(sibling,"Çalışma"),copy=fs_find(sub,"Düşünceler.txt");
    assert(copy>0&&!strcmp((char*)fs_data(copy),message));
    assert(fs_write(copy,"independent",11)&&!strcmp((char*)fs_data(id),message));
    int clash=fs_create(FS_DESK,NODE_FOLDER,"Belgelerim (2)");
    State before=state;
    group[1]=sibling;
    assert(fs_batch(group,2,FS_DESK,true,to)&&!memcmp(&state,&before,sizeof state));
    assert(fs_trash(clash)&&fs_remove(clash));
    assert(!fs_batch(group,2,FS_DESK,true,to)&&fs_child(FS_DESK,id));
    assert(fs_trash(sibling)&&fs_remove(sibling)&&!node(copy));
    puts("Files: recursive copy, independent contents, group move rollback, cycle check: PASS");
    assert(fs_trash(top)&&fs_remove(top)&&!node(child)&&!node(id));
    assert(fs_save());fs_init();
    assert(!node(child)&&fs_generation==4&&!fs_dirty);
    puts("PruvaFS: UTF-8, ancestor cycle, trash, restore, recursive deletion, remount: PASS");
}
static void fault_injection(void){
    int id=fs_create(FS_DOCS,NODE_NOTE,"deneme.txt");
    assert(id>0&&fs_write(id,"first",5)&&fs_save());
    u64 generation=fs_generation;
    for(int stage=1;stage<=3;stage++){
        writes=0;skip_write=stage;
        assert(fs_write(id,"later",5));
        assert(!fs_save()&&fs_failed&&fs_dirty);
        skip_write=0;
        fs_init();assert(volume&&fs_generation==generation&&!strcmp((char*)fs_data(id),"first"));
    }
    flushes=0;skip_flush=1;
    assert(fs_write(id,"more",4)&&!fs_save());
    skip_flush=0;fs_init();
    assert(fs_generation==generation&&!strcmp((char*)fs_data(id),"first"));
    writes=0;
    device[512+56]^=1;
    assert(fs_write(id,"after",5)&&!fs_save()&&!writes);
    device[512+56]^=1;fs_init();
    assert(!strcmp((char*)fs_data(id),"first"));
    assert(fs_write(id,"second",6)&&fs_save());
    int latest=volume_slot;
    u64 a=(DATA_LBA+latest*(DATA_SECTORS/2))*512ull;
    u64 b=(DATA_LBA+(latest^1)*(DATA_SECTORS/2))*512ull;
    device[a+512+76]^=1;
    writes=0;fs_init();
    assert(fs_recovered&&volume&&fs_generation==generation&&!strcmp((char*)fs_data(id),"first")&&!writes);
    device[b]^=1;fs_init();
    assert(!volume&&fs_failed&&!fs_save()&&!writes);
    device[a+512+76]^=1;device[b]^=1;
    fs_init();assert(volume&&!fs_recovered&&!strcmp((char*)fs_data(id),"second"));
    puts("PruvaFS: interrupted writes, flush error, disk change, fallback, double corruption: PASS");
}
static void check_share(void){
    char name[13];int id=fs_find(FS_DOCS,"İlk notum.txt");
    u32 secure_start=crc32(device,SHARE_LBA*512);
    u32 secure_end=crc32(device+512*(SHARE_LBA+SHARE_SECTORS),(DISK_MIN-SHARE_LBA-SHARE_SECTORS)*512);
    Fat vol;
    assert(fat_find(&vol,volume)&&vol.start==SHARE_LBA&&vol.bits==16&&!strcmp(vol.label,"PRUVAPAY"));
    FatItem items[8];bool truncated;
    assert(!fat_list(&vol,0,items,8,&truncated)&&!truncated);
    writes=0;
    assert(exchange_export(1,name)&&!writes);
    device[512*SHARE_LBA+39]^=1;
    assert(exchange_export(id,name)&&!writes);
    device[512*SHARE_LBA+39]^=1;
    device[512*(SHARE_LBA+1)+8]^=1;
    assert(exchange_export(id,name)&&!writes);
    device[512*(SHARE_LBA+1)+8]^=1;
    writes=0;skip_write=1;
    assert(exchange_export(id,name)&&writes==1);
    skip_write=0;
    assert(!exchange_export(id,name)&&!strcmp(name,"PRV00001.TXT"));
    assert(!exchange_export(id,name)&&!strcmp(name,"PRV00002.TXT"));
    assert(fat_list(&vol,0,items,8,&truncated)==2&&!truncated);
    assert(!strcmp(items[0].name,"İlk notum.txt"));
    assert(!strcmp(items[1].name,"İlk notum (2).txt")&&!strcmp(items[1].name,exchange_last_name()));
    u8 data[512];
    assert(!fat_read(&vol,items,data,1)&&fat_read(&vol,items,data,sizeof data));
    assert(!memcmp(data,fs_data(id),items[0].bytes));
    int copy;
    assert(!exchange_import(&vol,items,&copy)&&copy>0&&!memcmp(fs_data(copy),fs_data(id),node(id)->len));
    int again;
    assert(!exchange_import(&vol,items,&again)&&again>0&&copy!=again);
    assert(fat_list(&vol,0,items,1,&truncated)==1&&truncated);
    FatItem invalid=items[0];
    invalid.first=0xffffffff;assert(!fat_read(&vol,&invalid,data,sizeof data));
    invalid.first=items[0].first;
    u16 *table=(u16*)(device+512*(SHARE_LBA+1));
    table[invalid.first]=invalid.first;
    assert(!fat_read(&vol,&invalid,data,sizeof data));
    table[invalid.first]=0xffff;
    u8 *first=device+512*(SHARE_LBA+SHARE_FRONT);
    u8 old=*first;*first=0;
    assert(exchange_import(&vol,&invalid,&copy)&&copy==-1);*first=old;
    invalid.bytes=EXCHANGE_LIMIT+1;assert(exchange_import(&vol,&invalid,&copy));
    assert(crc32(device,SHARE_LBA*512)==secure_start);
    assert(crc32(device+512*(SHARE_LBA+SHARE_SECTORS),(DISK_MIN-SHARE_LBA-SHARE_SECTORS)*512)==secure_end);
    fs_init();
    puts("Exchange: GPT, export boundaries, no overwrite, malformed BPB/FAT/UTF-8, import duplicates: PASS");
}
static void boundary(void){
    u8 *data=malloc(FS_CAP);assert(data);memset(data,0x31,FS_CAP);
    int id=fs_create(FS_DOCS,NODE_NOTE,"Doluluk");
    u32 available=FS_CAP-state.used-1;
    assert(!fs_write(id,data,available+1));
    assert(fs_write(id,data,available)&&state.used==FS_CAP);
    u8 tag[32]={44};assert(!appdata_write(tag,"Paket",data,1234)&&node(id)->len==available);
    assert(fs_save());fs_init();
    assert(state.used==FS_CAP&&node(id)->len==available);
    assert(fs_write(id,"",0)&&fs_save());free(data);
    puts("PruvaFS: exact capacity, out-of-space rejection, release and save: PASS");
}
static void private_profile(void){
    const u8 salt[16]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
    /* hashlib.pbkdf2_hmac("sha256",b"pruva test secret",bytes(range(16)),600000) */
    const u8 expected[32]={0xf2,0xce,0x3f,0x6e,0xd0,0x41,0xaa,0xa2,0x9f,0x72,0x68,0xf9,0xa9,0xb9,0xe4,0x66,0xc1,0x7d,0x5c,0x23,0x59,0x43,0xb2,0x66,0x1a,0x08,0xd4,0xd7,0x8b,0x41,0x77,0xbe};
    VaultKey key,bad;
    rng_error=true;assert(!derive_begin("unavailable rng",NULL));rng_error=false;
    assert(derive_begin("pruva test secret",salt));
    assert(!derive_step()&&!derive_finish(&key));derive_cancel();
    assert(derive_begin("pruva test secret",salt));
    while(!derive_step())assert(derive_progress()<100);
    assert(derive_progress()==100&&derive_finish(&key)&&!derive_progress());
    assert(!memcmp(key.bytes,expected,32));
    bad=key;bad.bytes[10]^=0x55;
    payload=(const Payload*)media;
    memset(device,0,DISK_MIN*512);job=(InstallStatus){0};fs_init();
    int note=fs_create(FS_DOCS,NODE_NOTE,"Özel.txt");
    assert(note>0&&fs_write(note,"draft",5));
    Preferences owner=prefs;
    strcpy(owner.name,"Deniz");owner.us=1;
    assert(install_start_key(0,owner,true,&key));step();
    assert(job.phase==INST_DONE&&!strcmp((char*)fs_data(note),"draft"));
    payload=(const Payload*)(device+512*SYS_LBA);
    assert(payload->installed==2&&payload_ok(payload));
    u8 *a=device+DATA_LBA*512,*b=a+DATA_SECTORS*256;
    assert(!memcmp(a,"PRUVAFS2",8)&&!memcmp(b,"PRUVAFS2",8));
    assert(memcmp(a+72,b+72,12)&&memcmp(a+512,b+512,512));
    fs_init();
    assert(fs_locked&&fs_encrypted&&!volume&&prefs.us&&!memcmp(fs_salt,salt,16));
    writes=0;
    assert(!fs_unlock(&bad)&&!writes&&fs_locked&&!volume);
    assert(fs_unlock(&key)&&!fs_locked&&fs_encrypted&&volume&&!writes);
    assert(!strcmp(prefs.name,"Deniz")&&!strcmp((char*)fs_data(note),"draft"));
    assert(!fs_unlock(&bad)&&fs_unlock(&key));
    assert(fs_write(note,"second",6));
    rng_error=true;
    assert(!fs_save()&&!writes&&!strcmp((char*)fs_data(note),"second"));
    rng_error=false;
    skip_write=2;assert(!fs_save()&&!strcmp((char*)fs_data(note),"second"));
    skip_write=0;
    assert(fs_save()&&fs_generation==3&&!strcmp((char*)fs_data(note),"second"));
    fs_init();assert(fs_unlock(&key)&&!strcmp((char*)fs_data(note),"second"));
    a[512+33]^=1;writes=0;fs_init();
    assert(fs_unlock(&key)&&fs_recovered&&!strcmp((char*)fs_data(note),"draft"));
    b[512+77]^=1;fs_init();
    assert(!fs_unlock(&key)&&fs_locked&&!volume&&!writes);
    puts("PruvaFS 2: PBKDF2 known-answer, locked mount, AEAD, missing RNG, fault/recovery, double tamper: PASS");
}
static void remount(const VaultKey *key){
    fs_init();
    if(key)assert(fs_locked&&!volume&&fs_unlock(key));
    assert(volume==drives&&fs_encrypted==(key!=NULL)&&!fs_locked&&!fs_failed);
}
static void care_until(enum CarePhase phase){
    int limit=0;
    while(care_running()&&care.phase!=phase){care_step();assert(++limit<4096);}
    assert(care.phase==phase);
}
static void check_care(const VaultKey *key){
    StoreSpace s;
    assert(!fs_store_used()&&fs_check_committed());
    fs_change();assert(!care_space(&s)&&!care_begin(false,false)&&fs_save());
    assert(care_space(&s)&&s.capacity==fs_store_capacity()&&s.available==s.capacity&&!s.retained);
    int ids[5];
    unsigned sizes[]={10,4,3,2};
    u8 *sample=malloc(10*FS_CHUNK),*readback=malloc(4*FS_CHUNK);
    assert(sample&&readback);
    for(int i=0;i<4;i++){
        ids[i]=fs_unique(FS_DOCS,NODE_BINARY,"Parça",".bin");
        memset(sample,42+i,sizes[i]*FS_CHUNK);
        assert(ids[i]>=FS_FIRST&&fs_write(ids[i],sample,sizes[i]*FS_CHUNK-7));
    }
    assert(!fs_batch(ids+1,1,FS_DESK,false,ids+4)&&fs_save());
    assert(fs_trash(ids[0])&&fs_remove(ids[0])&&fs_save());
    remount(key);
    u64 old=state.objects[ids[1]].area.lba,generation=fs_generation;
    assert(care_space(&s)&&s.retained==10*FS_CHUNK&&s.used==9*FS_CHUNK&&s.shared==1);
    assert(s.moves==3&&s.relocate==s.used&&s.largest==s.capacity-19*FS_CHUNK&&s.after==s.capacity-s.used);
    writes=0;
    assert(!care_begin(true,false)&&!care_running()&&!writes);
    assert(care_begin(false,false)&&!care_begin(true,true)&&!care_space(&s));
    care_until(CARE_DONE);assert(care.verified==3&&care.percent==100&&!writes);
    care_cancel();assert(!care_running());
    /* A cached read must not mask a media change. No bank or record
     * writes are allowed before a complete successful verification. */
    assert(fs_read_at(ids[1],0,readback,1));
    device[old*512+35]^=1;
    assert(care_begin(true,true));care_until(CARE_ERROR);
    assert(care.current==ids[1]&&!writes&&fs_generation==generation);
    device[old*512+35]^=1;
    DiskPlan p=disk_plan(volume);
    u64 active=plan_data(p,volume->profiles,active_profile)+(DATA_SECTORS/2)*volume_slot;
    device[(active+p.unit)*512+43]^=1;
    assert(care_begin(true,true));care_until(CARE_ERROR);
    assert(!writes&&volume&&!fs_failed&&state.objects[ids[1]].area.lba==old);
    device[(active+p.unit)*512+43]^=1;
    assert(care_begin(true,true));care_until(CARE_REFRESH);
    care_cancel();assert(!writes&&fs_generation==generation);
    /* An interrupted first mirror leaves the untouched active generation. */
    skip_write=1;assert(care_begin(true,true));care_until(CARE_ERROR);skip_write=0;
    assert(fs_failed);remount(key);assert(fs_generation==generation);
    assert(care_begin(true,true));care_until(CARE_MOVE);assert(fs_generation==generation+1);
    care_step();assert(care.moved>0);care_cancel();assert(store_idle());
    remount(key);assert(care_space(&s)&&s.retained==0&&s.moves==3&&state.objects[ids[1]].area.lba==old);
    generation=fs_generation;
    assert(care_begin(true,true));care_until(CARE_MOVE);
    skip_write=writes+1;care_until(CARE_ERROR);skip_write=0;
    assert(store_idle()&&!fs_failed&&fs_generation==generation&&state.objects[ids[1]].area.lba==old);
    /* A cancelled copy or a failed new root cannot publish any subset. */
    assert(care_begin(true,true));care_until(CARE_PUBLISH);
    assert(care.moved==3&&fs_generation==generation&&state.objects[ids[1]].area.lba==old);
    care_cancel();remount(key);assert(fs_generation==generation);
    assert(care_begin(true,true));care_until(CARE_PUBLISH);
    skip_flush=flushes+1;care_until(CARE_ERROR);skip_flush=0;
    assert(fs_failed&&state.objects[ids[1]].area.lba==old&&store_idle());
    remount(key);assert(fs_generation==generation&&state.objects[ids[1]].area.lba==old);
    assert(care_begin(true,true));care_until(CARE_PUBLISH);
    if(key){
        /* Lose the second bank midway through a refresh. The first one
         * must already locate every new extent, including shared copies. */
        skip_flush=flushes+3;care_until(CARE_ERROR);skip_flush=0;
        assert(care.verified==3&&care.moved==3&&fs_generation==generation+1&&fs_failed);
        remount(key);
        assert(fs_generation==generation+1&&state.objects[ids[1]].area.lba<old);
        assert(care_space(&s)&&s.retained==9*FS_CHUNK&&!s.moves);
        assert(care_begin(true,true));care_until(CARE_DONE);
    }else{
        care_until(CARE_DONE);
        assert(care.verified==3&&care.moved==3);
    }
    assert(fs_generation==generation+2&&store_idle());
    remount(key);
    assert(care_space(&s)&&!s.retained&&!s.moves&&s.shared==1&&s.largest==s.capacity-s.used);
    assert(!care_begin(true,true)&&fs_check_committed());
    assert(state.objects[ids[1]].area.lba<old&&state.objects[ids[1]].area.lba==state.objects[ids[4]].area.lba);
    for(int i=1;i<=4;i++){
        u32 n=node(ids[i])->len;
        memset(sample,42+(i==4?1:i),n);
        assert(fs_read_at(ids[i],0,readback,n)&&!memcmp(sample,readback,n));
        assert(fs_trash(ids[i])&&fs_remove(ids[i]));
    }
    assert(fs_save()&&care_space(&s)&&!s.used&&s.retained==9*FS_CHUNK);
    assert(care_begin(true,true));care_until(CARE_DONE);
    assert(care_space(&s)&&!s.retained&&s.largest==s.capacity&&s.available==s.capacity);
    remount(key);
    free(sample);free(readback);
    printf("Care %u B %s: verify, consent, damaged root and object, mirror/copy/publish failures, cancel, clone relocation and cold remount: PASS\n",p.unit*512,key?"encrypted":"plain");
}
static void check_download(const VaultKey *key){
    const char *name="Kıyı.pva";
    const u32 size=FS_CHUNK*6+79;
    u8 *src=malloc(size),*dst=malloc(size);assert(src&&dst);
    for(u32 i=0;i<size;i++)src[i]=(i*181u+(i>>3))&255;
    writes=0;
    assert(!transfer_busy()&&!download_active());
    assert(download_begin("bozuk/ad",size)&&download_begin(name,0)&&download_begin(name,FS_FILE_LIMIT+1));
    assert(!download_begin(name,size)&&transfer_busy()&&download_active()&&!writes);
    assert(download_begin("ikinci",size)&&!care_begin(true,true));
    assert(download_data(src,FS_CHUNK-1)&&!writes);
    assert(download_finish()<0&&!transfer_busy()&&fs_find(FS_DOCS,name)<0);
    assert(!download_begin(name,size));
    assert(download_data(src,FS_CHUNK)&&writes>0);
    download_cancel();
    assert(!fs_dirty&&fs_find(FS_DOCS,name)<0&&!fs_store_used()&&store_idle());
    assert(!download_begin(name,size));
    assert(!download_data(src,size+1)&&!download_active());
    assert(!download_begin(name,size));
    skip_write=writes+1;
    assert(!download_data(src,FS_CHUNK)&&!download_active());
    skip_write=0;
    assert(!transfer_busy()&&!fs_dirty&&!fs_store_used());
    assert(!download_begin(name,size));
    assert(download_data(src,size));
    skip_flush=flushes+1;
    assert(download_finish()<0&&!download_active()&&fs_find(FS_DOCS,name)<0);
    skip_flush=0;
    remount(key);
    assert(!download_begin(name,size));
    /* An independent foreground save must not touch reserved records. */
    int other=fs_create(FS_DOCS,NODE_BINARY,name);
    assert(other>=FS_FIRST&&fs_write(other,src+1,size-1)&&fs_save());
    for(u32 i=0;i<size;){
        u32 n=min(7121+(i%8513),size-i);
        assert(download_data(src+i,n));i+=n;
    }
    int id=download_finish();assert(id>=FS_FIRST&&id!=other&&!transfer_busy());
    assert(node(id)->type==NODE_BINARY&&!strcmp(node(id)->name,"Kıyı (2).pva"));
    assert(fs_save()&&fs_check_committed());
    remount(key);
    assert(fs_read_at(other,0,dst,size-1)&&!memcmp(src+1,dst,size-1));
    assert(fs_read_at(id,0,dst,size)&&!memcmp(src,dst,size));
    assert(fs_trash(id)&&fs_remove(id)&&fs_trash(other)&&fs_remove(other)&&fs_save());
    fs_change();assert(fs_save());free(src);free(dst);
    printf("Download %u B %s: truncation, error, cancel, conflict, inert file, interleaved save and remount: PASS\n",
           disk_plan(volume).unit*512,key?"encrypted":"plain");
}
static void check_records(const VaultKey *key){
    u8 sample[PVA_STORE_SIZE],out[PVA_STORE_SIZE],tag[32],other[32],digest[32];
    u8 *pool=fs_record_pool();
    assert(!appdata_count()&&pool);
    u32 start=state.used;
    for(u32 i=0;i<sizeof sample;i++)sample[i]=(i*17u+31)^(i>>4);
    appdata_hash(sample,sizeof sample,tag);appdata_hash(sample,sizeof sample-1,other);
    assert(memcmp(tag,other,32)&&!appdata_read(tag,out));
    assert(!appdata_write(tag,"Invalid/name",sample,32));
    assert(!appdata_write(tag,"Empty",sample,0));
    assert(!appdata_write(tag,"Too big",sample,PVA_STORE_SIZE+1));
    int id=fs_create(FS_DOCS,NODE_NOTE,"Ayarlar.txt");
    assert(id>0&&fs_write(id,"hello",5)&&fs_fingerprint(id,digest));
    assert(appdata_write(tag,"Kumsal",sample,sizeof sample)&&appdata_count()==1);
    assert(!memcmp(pool+sizeof(AppRecord),sample,sizeof sample));
    assert(appdata_write(other,"Günlük",sample,39)&&appdata_count()==2);
    assert(!strcmp((char*)fs_data(id),"hello"));
    assert(fs_save());
    remount(key);
    AppRecord rec;
    assert(appdata_info(0,&rec)&&!strcmp(rec.name,"Kumsal")&&rec.length==sizeof sample);
    assert(!appdata_info(2,&rec)&&!appdata_info(-1,&rec));
    assert(appdata_read(tag,out)==sizeof sample&&!memcmp(out,sample,sizeof sample));
    assert(appdata_read(other,out)==39&&!memcmp(out,sample,39));
    assert(appdata_write(tag,"Kumsal",sample+10,123)&&appdata_read(tag,out)==123&&!memcmp(out,sample+10,123));
    assert(appdata_write(other,"Yeni",sample,901)&&!memcmp(fs_data(id),"hello",6));
    assert(fs_save());
    remount(key);
    assert(appdata_info(1,&rec)&&!strcmp(rec.name,"Yeni")&&rec.length==901);
    assert(appdata_read(other,out)==901&&!memcmp(out,sample,901));
    assert(appdata_read(tag,out)==123&&!memcmp(out,sample+10,123));
    /* Reject illegal lengths, overlapping files, duplicate package IDs
     * and non-terminated labels even before constructing a snapshot. */
    u32 n;
    assert(appdata_valid(&n)&&n==2*sizeof(AppRecord)+1024);
    AppRecord *a=(AppRecord*)pool,*b=(AppRecord*)(pool+sizeof(AppRecord)+123);
    u32 pos=node(id)->pos;
    node(id)->pos=2;fs_change();assert(!fs_save());node(id)->pos=pos;
    fs_failed=false;
    a->length=~0u;assert(!appdata_valid(&n));a->length=123;
    b->name[FS_NAME-1]='x';assert(!appdata_valid(&n));b->name[FS_NAME-1]=0;
    memcpy(b->id,a->id,32);assert(!appdata_valid(&n));memcpy(b->id,other,32);
    assert(appdata_valid(&n));
    u32 too_big=~0u;memcpy(prefs.app_bytes,&too_big,4);assert(!appdata_valid(&too_big));
    memcpy(prefs.app_bytes,&n,4);
    assert(appdata_delete(tag)&&!appdata_delete(tag)&&!appdata_read(tag,out));
    assert(appdata_info(0,&rec)&&!strcmp(rec.name,"Yeni"));
    assert(appdata_delete(other)&&!appdata_count());
    assert(fs_fingerprint(id,out)&&!memcmp(out,digest,32));
    for(int i=0;i<APP_DATA_MAX;i++){
        u8 key[32]={(u8)i};
        assert(appdata_write(key,"Program",sample,13+i));
    }
    assert(!appdata_write(tag,"Too many",sample,17));
    for(int i=APP_DATA_MAX-1;i>=0;i--){
        assert(appdata_info(i,&rec)&&rec.id[0]==i);
        assert(appdata_delete(rec.id));
    }
    assert(fs_trash(id)&&fs_remove(id)&&state.used==start&&fs_save());
    remount(key);
    assert(!appdata_count());
    printf("PVA %s: isolation, resize, delete, remount, malformed records, quota and file integrity: PASS\n",key?"encrypted":"plain");
}

static void check_archives(const VaultKey *key){
    const u32 bytes=144123;
    u8 *data=malloc(bytes);
    for(u32 i=0;i<bytes;i++)data[i]=rand()>>9;
    int root=fs_create(FS_DOCS,NODE_FOLDER,"Yolculuk"),folder=fs_create(root,NODE_FOLDER,"Öğeler");
    int note=fs_create(folder,NODE_NOTE,"Liste.txt"),bin=fs_create(folder,NODE_BINARY,"Veri.bin");
    int end=fs_create(root,NODE_NOTE,"Son.txt");
    assert(root>=0&&folder>=0&&bin>=0&&end>=0);
    assert(fs_write(note,"ada",3)&&fs_write(bin,data,bytes)&&fs_write(end,"last",4));
    int archive=-1,target=-1;
    assert(!archive_create(FS_DOCS,&root,1,&archive));
    assert(node(archive)->type==NODE_ARCHIVE&&fs_chunked(archive));
    assert(fs_save());remount(key);
    ZipIndex z;
    assert(!archive_open(archive,&z)&&z.count==5&&z.entries[4].size==4);
    u32 len=node(archive)->len;
    int corrupt=fs_create(FS_DOCS,NODE_ARCHIVE,"Bozuk.zip");
    u8 *copy=malloc(len);assert(copy&&fs_read_at(archive,0,copy,len));
    copy[z.entries[4].offset]^=1;
    assert(fs_write(corrupt,copy,len)&&fs_save());
    assert(!archive_extract(archive,file_revision[archive],-1,true,&target)&&target<0);
    assert(archive_extract(archive,file_revision[archive]+1,0,false,&target));
    State *before=malloc(sizeof *before);assert(before);*before=state;
    u32 revisions[FS_MAX];memcpy(revisions,file_revision,sizeof revisions);
    assert(archive_extract(corrupt,file_revision[corrupt],-1,false,&target));
    assert(!memcmp(before,&state,sizeof state)&&!fs_dirty&&target<0&&!memcmp(revisions,file_revision,sizeof revisions));
    skip_write=writes+1;
    assert(archive_extract(archive,file_revision[archive],-1,false,&target));
    skip_write=0;
    assert(!memcmp(before,&state,sizeof state)&&!fs_dirty&&target<0);
    assert(!archive_extract(archive,file_revision[archive],-1,false,&target));
    assert(target>0&&target!=root&&!strcmp(node(target)->name,"Yolculuk (2)"));
    assert(fs_save());remount(key);
    int nested=fs_find(fs_find(target,"Yolculuk"),"Öğeler");
    int extracted=fs_find(nested,"Veri.bin");
    assert(extracted>0&&fs_chunked(extracted)&&!memcmp(fs_data(extracted),data,bytes));
    assert(node(fs_find(nested,"Liste.txt"))->type==NODE_NOTE);
    assert(!archive_extract(archive,file_revision[archive],2,false,&target));
    nested=fs_find(fs_find(target,"Yolculuk"),"Öğeler");
    assert(nested>0&&fs_find(nested,"Liste.txt")>0&&fs_find(nested,"Veri.bin")<0);
    free(data);free(copy);free(before);
    printf("ZIP %s: nested tree, large members, CRC + I/O rollback, stale version, selection, remount: PASS\n",key?"encrypted":"plain");
}
static void walk_backup(void){
    int limit=0;
    while(backup.phase==BK_DERIVE||backup.phase==BK_EXPORT||backup.phase==BK_VERIFY||backup.phase==BK_IMPORT){
        backup_step();
        assert(++limit<10000&&backup.percent<=100);
    }
}
static void check_backup(const VaultKey *key){
    const char *phrase="Bu sadece bir test 42";
    const char *content="Pruva yedeği / İğneada Şelalesi";
    const u32 bytes=668895;
    u8 *data=malloc(bytes),hash[32],program[32]={0x45},record[40]={0x3b},saved[40]={0};
    for(u32 i=0;i<bytes;i++)data[i]=(i*331+3)^(i>>7);
    int a=fs_create(FS_DOCS,NODE_FOLDER,"Tarihçe");
    int t=fs_create(a,NODE_NOTE,"Başlık.txt"),id=fs_create(a,NODE_VIDEO,"Dosya.avi"),link=-1;
    assert(a>0&&id>0&&t>0&&fs_write(t,content,strlen(content))&&fs_write(id,data,bytes));
    assert(!fs_batch(&id,1,FS_DESK,false,&link)&&link>0);
    assert(fs_write_event(-1,2027,1,1,"Kutlama")>=0);
    assert(appdata_write(program,"Atölye testi",record,sizeof record));
    COPY(state.bookmarks[0],"https://example.com/");
    prefs.icon_style=3;fs_change();assert(fs_save());
    u64 start=fs_generation,before=state.objects[id].area.lba;
    assert(fs_fingerprint(id,hash));
    assert(!backup_export("abc")&&backup.phase==BK_ERROR);
    rng_error=true;assert(!backup_export(phrase));rng_error=false;
    assert(backup_export(phrase)&&!backup_open(NULL,NULL,phrase));
    backup_cancel();assert(!exchange_busy());
    Fat fat;assert(fat_find(&fat,volume));
    FatItem list[16];bool clipped;
    int count=fat_list(&fat,0,list,16,&clipped);
    assert(count>=0&&!clipped);
    assert(backup_export(phrase));
    while(backup.phase==BK_DERIVE)backup_step();
    backup_step();backup_cancel();
    assert(!exchange_busy()&&fat_list(&fat,0,list,16,&clipped)==count);
    assert(backup_export(phrase));walk_backup();
    assert(backup.phase==BK_SAVED&&!exchange_busy()&&backup.bytes%FS_CHUNK==0);
    assert(fs_generation==start&&backup.encrypted==(key!=NULL));
    assert(fat_list(&fat,0,list,16,&clipped)==count+1&&!clipped);
    FatItem item=list[count];
    assert(!strcmp(item.name,backup.name)&&item.bytes==backup.bytes);
    u8 *raw=device+512*(SHARE_LBA+SHARE_FRONT+(item.first-2)*fat.per_cluster);
    assert(!memcmp(raw,"PRUVAPB1",8));
    for(u32 i=0;i<item.bytes-36;i++)assert(memcmp(raw+i,data,36)&&memcmp(raw+i,content,strlen(content)));
    if(!key){
        FILE *f=fopen(".work/backup-test.pvb","wb");
        if(f){assert(fwrite(raw,1,item.bytes,f)==item.bytes);fclose(f);}
    }
    assert(backup.bytes<4*1024*1024);
    assert(fs_write(id,"tmp",3)&&fs_trash(link)&&fs_remove(link)&&fs_write(t,"new",3));
    assert(fs_write_event(fs_event(2027,1,1),2027,1,1,"")>=0);
    assert(appdata_delete(program));state.bookmarks[0][0]=0;
    prefs.icon_style=1;prefs.us=1;fs_change();assert(fs_save());
    u64 current=fs_generation;
    int keep=volume_slot;
    writes=0;
    FatItem malformed=item;malformed.bytes--;
    assert(!backup_open(&fat,&malformed,phrase));
    assert(backup_open(&fat,&item,"incorrect password 12"));walk_backup();
    assert(backup.phase==BK_ERROR&&!writes);
    raw[item.bytes-1]^=1;
    assert(backup_open(&fat,&item,phrase));walk_backup();
    assert(backup.phase==BK_ERROR&&!writes);
    raw[item.bytes-1]^=1;
    assert(backup_open(&fat,&item,phrase));walk_backup();
    assert(backup.phase==BK_READY&&backup.events>0&&!backup_restore(false)&&!writes);
    /* A swapped or damaged source between the two passes must never
       advance the committed root, even if extents were already staged. */
    raw[item.bytes-1]^=1;
    assert(backup_restore(true));walk_backup();
    assert(backup.phase==BK_ERROR&&volume_slot==keep&&fs_generation==current);
    raw[item.bytes-1]^=1;
    remount(key);assert(fs_generation==current&&!strcmp((char*)fs_data(t),"new"));
    writes=0;skip_write=2;
    assert(backup_open(&fat,&item,phrase));walk_backup();
    assert(!writes&&backup_restore(true));walk_backup();
    assert(backup.phase==BK_ERROR&&writes>=skip_write&&volume_slot==keep);
    skip_write=0;remount(key);
    assert(fs_generation==current&&!strcmp((char*)fs_data(t),"new"));
    writes=0;
    assert(backup_open(&fat,&item,phrase));walk_backup();
    assert(!writes&&backup.phase==BK_READY&&backup_restore(true));walk_backup();
    assert(backup.phase==BK_RESTORED&&volume_slot!=keep&&fs_generation==current+1);
    backup_cancel();remount(key);
    assert(fs_generation==current+1&&prefs.icon_style==3&&prefs.us==1);
    assert(!strcmp((char*)fs_data(t),content)&&!memcmp(fs_data(link),data,bytes));
    assert(!memcmp(fs_data(id),data,bytes)&&!memcmp(state.objects[id].digest,hash,32));
    assert(state.objects[id].area.lba==state.objects[link].area.lba&&state.objects[id].area.lba!=before);
    assert(fs_event(2027,1,1)>=0&&!strcmp(state.bookmarks[0],"https://example.com/"));
    assert(appdata_read(program,saved)==sizeof record&&!memcmp(saved,record,sizeof saved));
    printf("PVB %s: private package, cancel, bad password, damaged source, write faults, clone, records + cold mount: PASS\n",key?"encrypted":"plain");
    free(data);
}
static void check_collection(Fat *share,const FatItem *src,u8 *data,u32 n,const VaultKey *key){
    FatItem items[]={*src,*src,*src};
    bool flags[]={true,true,true};
    COPY(items[0].name,"Bir.bin");COPY(items[1].name,"İki.bin");COPY(items[2].name,"Üç.bin");
    int saved=0;
    State before=state;
    size_t old=fs_store_used();
    assert(!exchange_group(share,items,flags,3));
    assert(exchange_busy()&&exchange_group_name());
    while(exchange_percent()<38)assert(!exchange_continue(&saved)&&saved<0);
    assert(!memcmp(&before,&state,sizeof state)&&!fs_dirty);
    exchange_cancel();assert(!exchange_busy()&&fs_store_used()==old);
    for(int trial=0;trial<2;trial++){
        assert(!exchange_group(share,items,flags,3));
        const char *why=NULL;
        assert(!exchange_continue(&saved));
        if(trial){writes=0;skip_write=36;}else bad_read=true;
        while(exchange_busy()&&!why)why=exchange_continue(&saved);
        bad_read=false;skip_write=0;
        assert(why&&!exchange_busy()&&saved<0);
        assert(fs_store_used()==old&&!memcmp(&before,&state,sizeof state)&&!fs_dirty);
    }
    assert(!exchange_group(share,items,flags,3));
    while(exchange_percent()<38)assert(!exchange_continue(&saved)&&saved<0);
    int another=fs_create(FS_DOCS,NODE_BINARY,"Aynı anda.bin");
    assert(another>=FS_FIRST);
    data[0]^=42;
    assert(fs_write(another,data,n)&&fs_save());
    data[0]^=42;
    while(exchange_busy())assert(!exchange_continue(&saved));
    assert(saved>=FS_FIRST&&folder(saved)&&fs_save());
    remount(key);
    assert(folder(saved)&&fs_store_used()==old+4ull*33*FS_CHUNK);
    for(int i=0;i<3;i++){
        int found=fs_find(saved,items[i].name);
        assert(found>=0&&fs_chunked(found)&&!memcmp(fs_data(found),data,n));
        assert(state.objects[found].area.lba!=state.objects[another].area.lba);
    }
    data[0]^=42;
    assert(!memcmp(fs_data(another),data,n));
    data[0]^=42;
    assert(fs_trash(saved)&&fs_remove(saved)&&fs_trash(another)&&fs_remove(another)&&fs_save());
    assert(fs_store_used()==old);
    fs_change();assert(fs_save());remount(key);
    puts("Collection: cancel, read & write faults, concurrent save, extent reservation, publication & remount: PASS");
}
static void extended_test(bool protect){
    VaultKey secret={.salt={12,55,42},.bytes={17,28,32}};
    const VaultKey *key=protect?&secret:NULL;
    payload=(Payload*)media;
    fs_init();job=(InstallStatus){0};
    free(device);
    u64 sectors=protect?DISK_MIN+131072:2*DISK_MIN;
    device=calloc(sectors,512);assert(device);
    drives[0].ctx=device;drives[0].sectors=sectors;
    assert(install_start_key(0,prefs,true,key));step();
    assert(job.phase==INST_DONE);
    payload=(Payload*)(device+SYS_LBA*512);
    remount(key);
    assert(fs_generation==2&&fs_store_capacity()==((sectors-layout_plan(sectors,512).store-TAIL_SECTORS)/129)*FS_CHUNK);
    assert(!fs_store_used()&&fs_capacity()==fs_store_capacity()+FS_CAP);
    u32 used=state.used;
    int id=fs_create(FS_DOCS,NODE_BINARY,"Arşiv.bin");
    const u32 n=2*1024*1024+17;
    u8 *data=malloc(n),*b=malloc(n),digest[32];assert(b&&data);
    for(u32 i=0;i<n;i++)data[i]=i*17u+(i>>8);
    assert(id>=0&&fs_write(id,data,n)&&fs_chunked(id)&&fs_save());
    assert(fs_store_used()==33*FS_CHUNK&&state.used==used);
    u64 old=state.objects[id].area.lba;
    assert(old>=layout_plan(sectors,512).store&&(!memcmp(data,device+old*512,FS_CHUNK))!=protect);
    remount(key);
    assert(fs_chunked(id)&&!memcmp(fs_data(id),data,n)&&fs_fingerprint(id,digest));
    assert(!memcmp(digest,state.objects[id].digest,32));
    assert(fs_read_at(id,FS_CHUNK-7,b,FS_CHUNK+13)&&!memcmp(b,data+FS_CHUNK-7,FS_CHUNK+13));
    assert(!fs_read_at(id,n,b,1)&&!fs_read_at(id,n+1,b,0)&&fs_read_at(id,n,b,0));
    Fat share;
    assert(fat_find(&share,volume)&&share.bits==16&&share.sectors==layout_plan(sectors,512).length);
    assert(share.per_cluster==layout_plan(sectors,512).cluster&&share.clusters+2<=SHARE_FAT*256);
    u8 *share_data=device+SHARE_LBA*512;
    u32 meta=crc32(share_data,SHARE_FRONT*512);
    char output[13];
    writes=0;
    assert(!exchange_export_begin(id)&&exchange_busy()&&exchange_outgoing());
    assert(!exchange_export_step(output)&&!*output&&!writes);
    assert(exchange_percent()>0&&exchange_percent()<50);
    exchange_cancel();assert(!exchange_busy()&&!writes);
    assert(!exchange_export_begin(id));
    while(!writes)assert(!exchange_export_step(output)&&!*output&&exchange_busy());
    assert(exchange_percent()>50&&exchange_percent()<100);
    exchange_cancel();
    assert(crc32(share_data,SHARE_FRONT*512)==meta&&!exchange_busy());
    assert(!exchange_export_begin(id));
    file_revision[id]++;
    assert(exchange_export_step(output)&&!exchange_busy()&&!*output);
    assert(crc32(share_data,SHARE_FRONT*512)==meta);
    assert(!exchange_export(id,output)&&!strcmp(output,"PRV00001.BIN"));
    FatItem list[2];bool partial;
    assert(fat_list(&share,0,list,2,&partial)==1&&!partial&&list[0].bytes==n);
    assert(fat_read(&share,list,b,n)&&!memcmp(data,b,n));
    for(u32 i=n;i%((u32)share.per_cluster*512);i++)assert(!share_data[SHARE_FRONT*512+i]);
    printf("Share %lu MiB: cancel verify, cancel write, revision guard, FAT chain and padding: PASS\n",share.sectors>>11);
    int copy=-1;assert(!fs_batch(&id,1,FS_DESK,false,&copy));
    assert(copy>=0&&state.objects[copy].area.lba==old&&fs_store_used()==33*FS_CHUNK);
    data[0]^=12;
    writes=0;skip_write=3;
    assert(!fs_write(copy,data,n)&&state.objects[copy].area.lba==old);
    skip_write=0;
    assert(fs_write(copy,data,n)&&fs_store_used()==66*FS_CHUNK);
    u64 second=state.objects[copy].area.lba;assert(old!=second);
    assert(fs_read_at(copy,0,b,n)&&!memcmp(data,b,n));
    assert(fs_read_at(id,0,b,n)&&data[0]!=b[0]);
    assert(fs_save());
    u64 generation=fs_generation;
    data[1]^=3;assert(fs_write(copy,data,n));
    assert(state.objects[copy].area.lba!=old&&state.objects[copy].area.lba!=second);
    skip_write=2;writes=0;
    assert(!fs_save()&&fs_failed);
    skip_write=0;
    remount(key);
    data[1]^=3;
    assert(fs_generation==generation&&!memcmp(fs_data(copy),data,n)&&state.objects[id].area.lba==old);
    state.objects[id].area.lba=1;fs_change();writes=0;
    assert(!fs_save()&&!writes);remount(key);
    for(int k=0;k<3;k++){
        size_t offset=(old+129)*512+(k==0?17:FS_CHUNK+(k==1?22:496));
        device[offset]^=1;remount(key);
        assert(!fs_data(id)&&!fs_fingerprint(id,digest)&&!fs_read_at(id,FS_CHUNK,b,1));
        assert(!memcmp(fs_data(copy),data,n));
        device[offset]^=1;
    }
    remount(key);
    assert(fs_fingerprint(id,digest));
    assert(fs_trash(id)&&fs_remove(id)&&fs_save());
    assert(state.previous[id].lba==old);
    assert(fs_write(copy,data,n)&&state.objects[copy].area.lba!=old&&fs_save());
    assert(!state.previous[id].chunks);
    assert(fs_write(copy,data,n)&&state.objects[copy].area.lba==old);
    assert(fs_write(copy,"xyz",3)&&!fs_chunked(copy)&&!fs_store_used()&&fs_save());
    remount(key);
    assert(!node(id)&&!memcmp(fs_data(copy),"xyz",3));
    printf("PruvaStore %s: clone, immutable records, cross-chunk reads, interrupted write, invalid extent, data and trailer damage, reclamation: PASS\n",protect?"encrypted":"plain");
    check_care(key);check_download(key);
    data[0]^=12;
    check_collection(&share,list,data,n,key);
    free(b);free(data);
    check_records(key);check_archives(key);check_backup(key);
}
static bool fill_stream(void *arg,u8 *dest,u32 n){
    memset(dest,*(u8*)arg,n);return true;
}
static void wait_password(void){
    for(int i=0;i<10000;i++){
        if(password.phase!=PW_COPY&&password.phase!=PW_COMMIT)return;
        password_step();assert(password.percent<=100);
    }
    assert(0);
}
static void test_password(VaultKey *old){
    VaultKey replacement={.salt={34,56,78},.bytes={0x33,0x77,0xaa}};
    static u8 bytes[1236543];
    for(u32 i=0;i<sizeof bytes;i++)bytes[i]=i*123^(i>>15);
    int file=fs_create(FS_DOCS,NODE_BINARY,"Rapor.bin"),copy,small=fs_create(FS_DOCS,NODE_NOTE,"Özet");
    assert(file>=0&&small>=0&&fs_write(small,"Okyanus",7)&&fs_write(file,bytes,sizeof bytes));
    assert(!fs_batch(&file,1,FS_DESK,false,&copy)&&fs_save());
    writes=0;
    u64 lba=state.objects[file].area.lba,gen=fs_generation;
    assert(!password_begin(old,&replacement,false)&&!password_begin(&replacement,old,true)&&!writes);
    assert(!password_begin(old,old,true)&&password_begin(old,&replacement,true));
    password_step();assert(password.phase==PW_COPY&&writes>0&&password_cancel());
    assert(fs_unlock(old)&&fs_generation==gen&&state.objects[file].area.lba==lba);
    writes=0;skip_write=3;
    assert(password_begin(old,&replacement,true));wait_password();
    assert(password.phase==PW_ABORTED&&fs_unlock(old)&&!fs_unlock(&replacement));
    skip_write=0;
    fs_init();assert(profile_select(2)&&fs_unlock(old)&&fs_generation==gen&&state.objects[file].area.lba==lba);
    assert(!memcmp(fs_data(file),bytes,sizeof bytes)&&!strcmp((const char*)fs_data(small),"Okyanus"));
    assert(password_begin(old,&replacement,true));wait_password();
    assert(password.phase==PW_DONE&&fs_generation==gen+2&&fs_unlock(&replacement)&&!fs_unlock(old));
    assert(state.objects[file].area.lba!=lba&&state.objects[copy].area.lba==state.objects[file].area.lba);
    u64 base=plan_data(disk_plan(volume),volume->profiles,active_profile);
    for(int i=0;i<2;i++)assert(!memcmp(device+(base+i*DATA_SECTORS/2)*512+56,replacement.salt,16));
    assert(password_cancel());fs_init();
    assert(profile_select(2)&&!fs_unlock(old)&&fs_unlock(&replacement)&&fs_generation==gen+2);
    assert(!memcmp(fs_data(copy),bytes,sizeof bytes)&&!strcmp((char*)fs_data(small),"Okyanus"));
    assert(fs_write(small,"Ok",2)&&fs_save());
    /* The remaining contiguous space is smaller than this object. */
    int bulk=fs_create(FS_DOCS,NODE_BINARY,"Film.bin");u8 mark=77,probe[32];
    u32 size=fs_store_capacity()*3/5;
    assert(bulk>=0&&fs_stream_write(bulk,size,fill_stream,&mark)&&fs_save());
    assert(password_begin(&replacement,old,true));wait_password();
    assert(password.phase==PW_ABORTED&&password_cancel());
    fs_init();assert(profile_select(2)&&fs_unlock(&replacement));
    assert(fs_read_at(bulk,size-32,probe,32)&&probe[31]==mark);
    assert(!strcmp((const char*)fs_data(small),"Ok"));
    puts("Password: insufficient spare space keeps the current login and large object: PASS");
    puts("Password: verify current key, cancel, write failure, re-encrypt unique objects, both generations, cold login: PASS");
}
static void check_native_edges(Drive *d){
    /* Mix unaligned reads and writes, including ranges across the end of
     * a 64 KiB DMA transfer. A simulated 4Kn controller rejects split I/O. */
    static u8 expected[160*512],scratch[160*512];
    for(unsigned i=0;i<sizeof expected;i++)expected[i]=i*97u+(i>>11);
    assert(volume_write(d,0,160,expected));
    for(int i=0;i<128;i++){
        int start=rand()%16,len=1+rand()%143;
        memset(scratch,i,512*len);
        assert(volume_write(d,start,len,scratch));
        memset(expected+start*512,i,512*len);
        assert(disk_read(d,start,len,scratch)&&!memcmp(scratch,expected+start*512,512*len));
        assert(!memcmp(device,expected,sizeof expected));
    }
    int count=writes;bad_read=true;
    assert(!volume_write(d,1,1,scratch)&&writes==count);
    bad_read=false;
    assert(!volume_write(d,d->sectors-1,2,scratch)&&!disk_read(d,d->sectors,1,scratch));
    memset(device,0,sizeof expected);
    writes=0;
    device[192<<20]=1;
    assert(install_start(0,prefs,true));step();
    assert(job.phase==INST_ERROR&&!writes&&device[192<<20]==1);
    device[192<<20]=0;install_cancel();
    assert(install_start(0,prefs,true));install_step();d->logical_bytes=512;
    install_step();assert(job.phase==INST_ERROR&&!writes);
    d->logical_bytes=4096;install_cancel();
    puts("4Kn: partial reads/writes, adjacent bytes, short I/O protection, full disk scan and geometry change: PASS");
}
static void test_profiles(bool native){
    payload=(Payload*)media;fs_init();job=(InstallStatus){0};
    free(device);
    u64 sectors=native?DISK_MIN*6:DISK_MIN*3;
    DiskPlan p=layout_plan(sectors,native?4096:512);
    u32 used_blocks=2*(128+p.unit);
    device=calloc(sectors,512);assert(device);
    drives[0].ctx=device;drives[0].sectors=sectors;drives[0].profiles=0;
    drives[0].logical_bytes=512*p.unit;
    if(native){info.efi=1;check_native_edges(drives);}
    VaultKey keys[4]={0};
    for(int j=0;j<4;j++){
        keys[j].bytes[0]=3+j;keys[j].salt[0]=7+j;
    }
    assert(plan_limit(layout_plan(DISK_MIN,512))==1&&plan_limit(layout_plan(2*DISK_MIN,512))==2&&plan_limit(p)==4);
    assert(!install_profiles(0,prefs,true,NULL,5)&&!install_profiles(0,prefs,true,NULL,0));
    assert(install_profiles(0,prefs,true,keys,4));step();
    assert(job.phase==INST_DONE&&layout_profiles(device,p)==4);
    payload=(Payload*)(device+p.system*512);
    remount(keys);
    if(native){check_care(keys);check_download(keys);}
    if(native){
        assert(boot->efi&&p.unit==8&&p.store%8==0&&p.system%8==0);
        u8 *copy=device+(p.system+SYSTEM_SECTORS)*512;
        assert(!memcmp(copy,payload,MAX_PAYLOAD));
        copy[4096+33]^=1;
        service_expect(REPAIR_COPY);assert(service_start(REPAIR_COPY,true));
        skip_write=writes+7;service_finish();skip_write=0;
        assert(service.phase==SRV_ERROR&&payload_ok(payload)&&!valid_header((Payload*)copy));
        service_expect(REPAIR_COPY);assert(service_start(REPAIR_COPY,true));service_finish();
        assert(service.phase==SRV_DONE&&!memcmp(copy,payload,MAX_PAYLOAD)&&service_close());
        Fat share;char name[13];int item=fs_find(FS_DOCS,"İlk notum.txt");
        assert(fat_find(&share,volume)&&share.bits==16&&share.start==p.share&&share.per_cluster==p.cluster);
        for(int i=0;i<16;i++)assert(!exchange_export(item,name));
        FatItem entries[20];bool cut;
        assert(fat_list(&share,0,entries,20,&cut)==16&&!cut);
        for(int i=0;i<16;i++){
            u8 text[512];
            assert(fat_read(&share,entries+i,text,sizeof text)&&!memcmp(text,fs_data(item),entries[i].bytes));
        }
        puts("4Kn: interrupted repair and recovery, aligned sector writes, FAT16 export and reread: PASS");
    }
    assert(!active_profile&&profile_count()==4&&!profile_picker&&profile_status(0)==PROFILE_LOCKED);
    static u8 block[99443];
    for(u32 i=0;i<sizeof block;i++)block[i]=i^(i>>4);
    int note=fs_create(FS_DOCS,NODE_NOTE,"Taslak");
    int stamp=fs_create(FS_DOCS,NODE_BINARY,"Dosya.bin");
    assert(fs_write(note,"secret",6)&&fs_write(stamp,block,sizeof block));
    assert(fs_write_event(-1,2027,1,1,"Kutlama")>=0&&fs_save());
    u64 first=state.objects[stamp].area.lba;
    u32 primary_record=crc32(device+p.data*512,DATA_SECTORS*512);
    u32 objects=crc32(device+first*512,used_blocks*512);
    u64 limit=plan_end(p,4,0);
    assert(limit==plan_data(p,4,1)&&first+used_blocks<=limit);
    writes=0;
    assert(!profile_create(0,"Yok",keys,false)&&!profile_create(1,"Kişi",keys+1,false));
    assert(!profile_create(4,"Kişi",keys+1,true)&&!profile_create(1,"Kişi",NULL,true));
    assert(!profile_create(1,"a/b",keys+1,true)&&!writes);
    assert(profile_create(1,"İpek",keys+1,true)&&!profile_create(1,"Yok",keys+1,true));
    assert(!strcmp((const char*)fs_data(note),"secret")&&fs_event(2027,1,1)>=0);
    assert(profile_status(1)==PROFILE_LOCKED&&profile_status(2)==PROFILE_FREE&&profile_status(4)==PROFILE_MISSING);
    for(int i=2;i<4;i++){
        u64 pos=plan_data(p,4,i);
        assert(plan_end(p,4,i-1)==pos);
        device[(pos+7)*512]=1;writes=0;
        assert(!profile_create(i,"Test",keys+i,true)&&!writes);
        device[(pos+7)*512]=0;
        assert(profile_create(i,i==2?"Cem":"Kaan",keys+i,true));
    }
    fs_init();assert(profile_picker&&fs_locked&&!volume);
    assert(!profile_select(4)&&profile_select(1)&&!profile_picker&&fs_locked);
    assert(!fs_unlock(keys)&&!volume&&profile_return()&&profile_picker);
    assert(profile_select(1)&&fs_unlock(keys+1)&&active_profile==1);
    assert(!fs_unlock(keys)&&!profile_return()&&!profile_select(0)&&!profile_create(0,"Test",keys,true));
    assert(!strcmp(prefs.name,"İpek")&&!node(note)&&!node(stamp)&&fs_event(2027,1,1)<0);
    int id=fs_create(FS_DOCS,NODE_BINARY,"İpek.bin");
    block[0]^=0x55;
    assert(fs_write(id,block,sizeof block)&&fs_save());
    u64 second=state.objects[id].area.lba;
    assert(second==plan_store(p,4,1)&&second+used_blocks<=plan_end(p,4,1));
    assert(!memcmp(fs_data(id),block,sizeof block));
    state.objects[id].area.lba=first;fs_change();writes=0;
    assert(!fs_save()&&!writes);fs_init();
    for(unsigned i=2;i<4;i++){
        assert(profile_picker&&profile_select(i)&&!fs_unlock(keys+1)&&fs_unlock(keys+i));
        assert(active_profile==i&&!node(id));
        int a=fs_create(FS_MUSIC,NODE_BINARY,"Müzik.bin");
        assert(fs_write(a,block,sizeof block)&&fs_save());
        assert(state.objects[a].area.lba==plan_store(p,4,i));
        if(i==2)test_password(keys+i);
        fs_init();
    }
    assert(profile_select(1)&&fs_unlock(keys+1)&&!memcmp(fs_data(id),block,sizeof block));
    assert(crc32(device+p.data*512,DATA_SECTORS*512)==primary_record);
    assert(crc32(device+first*512,used_blocks*512)==objects);
    fs_init();block[0]^=0x55;
    assert(profile_select(0)&&fs_unlock(keys)&&!memcmp(fs_data(stamp),block,sizeof block));
    assert(!strcmp((const char*)fs_data(note),"secret"));
    assert(fs_event(2027,1,1)>=0);
    device[1024*p.unit+4*128+32]^=1;
    assert(!disk_existing(drives,payload->uuid));device[1024*p.unit+4*128+32]^=1;
    assert(disk_existing(drives,payload->uuid));
    printf("Profiles %u B: 4 partitions, passwords, private data, replay bounds, primary unmodified and cold sign-in: PASS\n",512*p.unit);
}
static void check_plans(void){
    assert(!valid_plan(layout_plan(DISK_4K_MIN-8,4096)));
    assert(!valid_plan(layout_plan(DISK_4K_MIN+1,4096)));
    assert(!valid_plan(layout_plan(DISK_4K_MIN,2048)));
    for(int k=0;k<32;k++){
        u64 sectors=k<8?DISK_4K_MIN+k*2048ull:1ull<<(k+12);
        DiskPlan p=layout_plan(sectors,4096);
        assert(valid_plan(p)&&p.unit==8&&p.bios==48&&p.tail==40);
        assert(p.system<=HEAD_SECTORS&&p.system%8==0&&p.data>p.system+2*SYSTEM_SECTORS);
        assert(p.share+p.length<p.store&&p.store+p.tail<sectors);
        u32 clusters=(p.length-p.front)/p.cluster;
        assert(clusters>=4085&&clusters+2<=SHARE_FAT*256&&p.cluster%8==0);
        for(unsigned count=1;count<=plan_limit(p);count++){
            u64 last=0;
            for(unsigned i=0;i<count;i++){
                u64 data=plan_data(p,count,i),store=plan_store(p,count,i),end=plan_end(p,count,i);
                assert(data>=last&&data+DATA_SECTORS<=store&&store<end&&end<=sectors-p.tail);
                assert(!(data%8)&&!(store%8)&&!(end%8));last=end;
            }
        }
    }
}
int main(int argc,char **argv){
    assert(argc==2);
    FILE *fp=fopen(argv[1],"rb");assert(fp);
    media=malloc(MAX_PAYLOAD);
    assert(fseek(fp,SYS_LBA*512,SEEK_SET)==0&&fread(media,1,MAX_PAYLOAD,fp)==MAX_PAYLOAD);
    fclose(fp);payload=(Payload*)media;
    assert(payload_ok(payload)&&!payload->installed);
    for(u32 step=1;step<=32;step*=2){
        u64 sectors=DISK_MIN*step;
        assert(layout_plan(sectors,512).cluster==step&&layout_plan(sectors*2-1,512).cluster==step);
        assert(layout_plan(sectors,512).length==SHARE_SECTORS*step);
        assert(SHARE_LBA+layout_plan(sectors,512).length<layout_plan(sectors,512).store);
        if(sectors>=STORE_MIN)assert(layout_plan(sectors,512).store+TAIL_SECTORS<sectors);
        assert((layout_plan(sectors,512).length-SHARE_FRONT)/step+2<=SHARE_FAT*256);
    }
    assert(layout_plan(1ull<<50,512).cluster==32);
    check_plans();
    device=calloc(DISK_MIN,512);assert(device);
    drive_add(&(Drive){.model="RAM",.bus="TEST",.sectors=DISK_MIN,.ctx=device,.transfer=transfer,.flush=flush});
    fs_init();char result[13];assert(exchange_export(FS_FIRST,result)&&!writes);check_install();check_layout();check_service();check_share();check_files();fault_injection();boundary();private_profile();extended_test(false);extended_test(true);test_profiles(false);test_profiles(true);
    return 0;
}
