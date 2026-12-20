/* Installation touches only the explicitly chosen, fully zero-checked disk.
 * Keep LBA 0 empty until the two snapshots and the entire boot image verify.
 * No host-device opening, shell commands or firmware disk writes are used. */
#include "setup.h"
#include "io_private.h"
static Layout *layout;
static Drive *target;
static DiskPlan plan;
static Preferences profile;
static const u8 *bytes;
static u64 write_pos;
static u8 uuid[16];
InstallStatus job;
static VaultKey install_key;
static bool protected_profile;
static unsigned requested_slots;
static void forget(void){
    secure_erase(&install_key,sizeof install_key);protected_profile=false;
}
static void fail(const char *reason){
    forget();job.phase=INST_ERROR;job.error=reason;
    logf_("INSTALL stopped: %s\n",reason);
}
bool install_start(int i,Preferences settings,bool confirmed){
    return install_start_key(i,settings,confirmed,NULL);
}
bool install_start_key(int i,Preferences settings,bool confirmed,const VaultKey *key){
    return install_profiles(i,settings,confirmed,key,1);
}
bool install_profiles(int i,Preferences settings,bool confirmed,const VaultKey *key,unsigned count){
    if(!confirmed||i<0||i>=drive_count||payload->installed||volume||
       (job.phase!=INST_OFF&&job.phase!=INST_ERROR)||!settings.name[0])return false;
    Drive *d=drives+i;
    if(!disk_probe_blank(d))return false;
    if(!layout)layout=alloc(sizeof *layout,4096);
    target=d;profile=settings;
    for(int n=0;n<16;n+=4){u32 v=random32();memcpy(uuid+n,&v,4);}
    uuid[7]=(uuid[7]&15)|0x40;uuid[8]=(uuid[8]&63)|0x80;
    plan=disk_plan(target);
    if(!layout_build_plan(layout,payload,plan,uuid,count))return false;
    requested_slots=count;
    forget();
    if(key){
        install_key=*key;protected_profile=true;
        layout->header.installed=2;
        layout->header.head_crc=crc32(&layout->header,offsetof(Payload,head_crc));
    }
    bytes=(const u8*)payload;
    job=(InstallStatus){.phase=INST_SCAN,.total=d->sectors};
    logf_("INSTALL preflight drive=%d device=%s sectors=%lu\n",i,d->bus,d->sectors);
    return true;
}
void install_cancel(void){
    if(job.phase==INST_SCAN || job.phase==INST_ERROR){forget();job=(InstallStatus){0};target=NULL;}
}
static bool write_checked(u64 at,int n,const void *data){
    return volume_write(target,at,n,data)&&disk_flush(target)&&volume_verify(target,at,n,data);
}
static bool boot_chunk(bool verify){
    u32 ncore=payload->size/512,nefi=payload->ebytes/512;
    u32 notices=(payload->mbr-payload->notices)/512;
    const void *src;
    u32 n;
    u64 lba;
    if(write_pos<ncore*2){
        u32 relative=write_pos%ncore;
        lba=plan.system+(write_pos<ncore?0:SYSTEM_SECTORS)+relative;
        if(!relative){n=1;src=&layout->header;}
        else{n=min(2048,ncore-relative);src=bytes+relative*512;}
    }else{
        lba=plan.system+2*SYSTEM_SECTORS;
        if(write_pos==2*ncore){
            src=bytes+payload->efi;
            n=nefi+(nefi%plan.unit?0:notices);
        }else{
            /* The UEFI executable and notices are distinct FAT chains. */
            lba+=align_up(nefi,plan.unit);
            src=bytes+payload->notices;n=notices;
        }
    }
    bool ok=verify?volume_verify(target,lba,n,src):volume_write(target,lba,n,src);
    if(!ok)return false;
    write_pos+=n;
    job.percent=(verify?68:40)+(verify?17:28)*write_pos/(2*ncore+nefi+notices);
    if(write_pos>=2*ncore+nefi+notices){
        if(!verify&&!disk_flush(target))return false;
        job.phase=verify?INST_FS:INST_CHECK;
        write_pos=0;
    }
    return true;
}
void install_step(void){
    if(job.phase!=INST_OFF&&job.phase!=INST_ERROR&&job.phase!=INST_DONE&&
       (!target||target->sectors!=plan.sectors||disk_plan(target).unit!=plan.unit)){
        fail("Disk düzeni değişti. Kurulum durduruldu.");return;
    }
    switch(job.phase){
    case INST_SCAN:{
        u64 rest=job.total-job.checked;
        u32 n=rest>4096?4096:(u32)rest;
        if(!disk_empty_range(target,job.checked,n)){
            fail("Diskte veri bulundu veya disk okunamadı. Hiçbir şey yazılmadı.");break;
        }
        job.checked+=n;job.percent=job.checked*40/job.total;
        if(job.checked==job.total){
            if(!disk_probe_blank(target)){fail("Disk değişti. Hiçbir şey yazılmadı.");break;}
            logf_("INSTALL verified blank disk; writing boot payload\n");
            write_pos=0;job.phase=INST_WRITE;
        }
        break;}
    case INST_WRITE:if(!boot_chunk(false))fail("Sistem dosyaları yazılamadı.");break;
    case INST_CHECK:if(!boot_chunk(true))fail("Yazılan sistem dosyaları doğrulanamadı.");break;
    case INST_FS:
        target->profiles=requested_slots;
        if(!fs_seed_key(target,uuid,profile,protected_profile?&install_key:NULL)){fail("Kullanıcı dosyaları kaydedilemedi.");break;}
        forget();job.percent=92;job.phase=INST_GPT;break;
    case INST_GPT:
        if(!write_checked(plan.share,plan.front,layout->share)||
           !write_checked(target->sectors-plan.tail,plan.tail,layout->tail)||
           !write_checked(plan.unit,plan.system-plan.unit,layout->front+plan.unit*512)||
           !disk_partitioned(target,uuid,true)||!write_checked(0,plan.unit,layout->front)||
           !disk_existing(target,uuid)){
            fail("Önyükleme bölümü doğrulanamadı.");break;
        }
        job.percent=100;job.phase=INST_DONE;
        logf_("INSTALL complete %s GPT + ESP + PruvaFS verified\n",target->bus);break;
    default:break;
    }
}
