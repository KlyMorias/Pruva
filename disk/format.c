/* One on-disk layout implementation for the USB image and the installer.
 * No I/O is performed here. The caller is responsible for target validation. */
#include "format.h"
#include <string.h>

static void put16(uint8_t *p, uint16_t v){memcpy(p,&v,2);}
static void put32(uint8_t *p, uint32_t v){memcpy(p,&v,4);}
static void put64(uint8_t *p, uint64_t v){memcpy(p,&v,8);}
static void wide(uint8_t *p,const char *v){for(;*v;v++,p+=2)*p=*v;}
static uint32_t sectors_for(uint32_t bytes) { return (bytes+511)/512; }

bool payload_shape(const Payload *p) {
    if(!p || !valid_header(p) || p->size%512 || p->assets!=512+p->kbytes ||
       p->abytes>p->size-p->assets || p->efi!=p->assets+p->abytes ||
       !p->ebytes || p->ebytes>p->size-p->efi || p->notices!=p->efi+p->ebytes ||
       !p->notice_bytes || p->notice_bytes>p->size-p->notices ||
       p->mbr!=p->notices+sectors_for(p->notice_bytes)*512 ||
       ((p->ebytes|p->kbytes|p->abytes)&511) ||
       p->mbr>p->size-512 || p->bios!=p->mbr+512 ||
       p->size<STAGE_BYTES || p->bios!=p->size-STAGE_BYTES) return false;
    return true;
}
bool payload_ok(const Payload *p) {
    return payload_shape(p)&&crc32(p+1,p->size-512)==p->checksum;
}

static const uint8_t esp_type[16]={0x28,0x73,0x2a,0xc1,0x1f,0xf8,0xd2,0x11,0xba,0x4b,0x00,0xa0,0xc9,0x3e,0xc9,0x3b};
/* Microsoft Basic Data GUID. This partition is separate from the ESP
 * and both PruvaFS snapshots. Other operating systems can mount it. */
static const uint8_t exchange_type[16]={0xa2,0xa0,0xd0,0xeb,0xe5,0xb9,0x33,0x44,0x87,0xc0,0x68,0xb6,0xb7,0x26,0x99,0xc7};
static const uint8_t data_type[16]={0x50,0x52,0x56,0x46,0x10,0x22,0x9a,0x45,0xb6,0x48,0x07,0x01,0x89,0x65,0xde,0x01};

static void partition(uint8_t *t,const uint8_t type[16],const uint8_t *u,
                      unsigned index,uint64_t start,uint64_t end,DiskPlan p,const char *label){
    memcpy(t,type,16);
    if(index==4)t[15]=2;
    if(index>4)t[15]=3;
    memcpy(t+16,u,16);t[16]^=index;
    put64(t+32,start/p.unit);put64(t+40,end/p.unit-1);
    wide(t+56,label);
}
static void parts(uint8_t *t,const uint8_t *u,bool installed,DiskPlan p,unsigned count) {
    partition(t,esp_type,u,1,ESP_LBA,p.data,p,"Pruva EFI");t+=128;
    if(installed){
        partition(t,data_type,u,2,p.data,p.share,p,"Pruva Data");t+=128;
    }
    partition(t,exchange_type,u,3,p.share,p.share+p.length,p,"Pruva Paylasim");
    if(installed&&p.sectors>=STORE_MIN){
        t+=128;
        partition(t,data_type,u,4,p.store,plan_end(p,count,0),p,"Pruva Store");
        for(unsigned i=1;i<count;i++){
            t+=128;
            char title[]="Pruva Profile 2";
            title[sizeof title-2]='1'+i;
            partition(t,data_type,u,4+i,plan_data(p,count,i),plan_end(p,count,i),p,title);
        }
    }
}
static void gpt(uint8_t *h,DiskPlan p,bool backup,const uint8_t *id,uint32_t crc) {
    uint64_t n=p.sectors/p.unit,tail=p.tail/p.unit;
    memcpy(h,"EFI PART",8);put32(h+8,65536);put32(h+12,92);
    put64(h+24,backup?n-1:1);put64(h+32,backup?1:n-1);
    put64(h+40,tail+1);put64(h+48,n-tail-1);memcpy(h+56,id,16);
    put64(h+72,backup?n-tail:2);put32(h+80,128);put32(h+84,128);
    put32(h+88,crc);put32(h+16,crc32(h,92));
}

unsigned layout_profiles(const uint8_t *front,DiskPlan p){
    unsigned count=1;
    while(count<PROFILE_MAX&&front[1024*p.unit+128*(count+3)])count++;
    return count;
}
/* Compare the disk to the entire layout we know how to write, including
 * the backup table. Checking the first table's CRC alone can miss a change
 * in usable LBAs, an added partition or an inconsistent backup. */
bool gpt_matches(const uint8_t *front,const uint8_t *tail,const uint8_t *uuid,
                 DiskPlan p,bool before_mbr){
    if(!valid_plan(p)||!front||!tail||!uuid)return false;
    uint64_t sectors=p.sectors/p.unit;
    uint32_t bps=p.unit*512;
    uint8_t table[16384]={0},a[4096]={0},b[4096]={0};
    if(before_mbr){
        if(memcmp(front,a,bps))return false;
    }else{
        uint8_t m[66]={0};
        m[2]=2;m[4]=0xee;m[5]=m[6]=m[7]=0xff;
        put32(m+8,1);put32(m+12,sectors>0xffffffffu?0xffffffffu:sectors-1);
        m[64]=0x55;m[65]=0xaa;
        if(memcmp(front+446,m,sizeof m))return false;
    }
    unsigned count=layout_profiles(front,p);
    if(count>plan_limit(p))return false;
    parts(table,uuid,true,p,count);
    if(memcmp(table,front+2*bps,sizeof table)||memcmp(table,tail,sizeof table))return false;
    uint32_t crc=crc32(table,sizeof table);
    gpt(a,p,false,uuid,crc);
    gpt(b,p,true,uuid,crc);
    return !memcmp(a,front+bps,bps)&&!memcmp(b,tail+sizeof table,bps);
}
static void dirent(uint8_t *d,const char *name,int attr,uint32_t cluster,uint32_t size) {
    memcpy(d,name,11);d[11]=attr;
    put16(d+20,cluster>>16);put16(d+26,cluster);put32(d+28,size);
    put16(d+16,0x5c21);put16(d+18,0x5c21);put16(d+24,0x5c21);
}
static void chain(uint8_t *fat,int bits,uint32_t begin,uint32_t count) {
    for(uint32_t i=0;i<count;i++){
        uint32_t val=i+1<count ? begin+i+1 : 0x0fffffff;
        if(bits==32)put32(fat+(begin+i)*4,val);
        else put16(fat+(begin+i)*2,val);
    }
}
/* The CD carries a smaller FAT16 emulation image to stay within the
 * El Torito 16-bit size limit. Fixed disks use FAT32 with one block per cluster. */
static uint32_t esp(uint8_t *b,const Payload *p,bool cd,DiskPlan plan) {
    const unsigned bps=512*plan.unit,reserved=cd?1:32,fsz=cd?240:plan.fat/plan.unit,bits=cd?16:32;
    const uint32_t sec=cd?CD_ESP_SECTORS:plan.esp/plan.unit;
    uint8_t *fat=b+bps*reserved,*root=fat+fsz*2*bps;
    uint8_t *efi=root+(cd?32:1)*bps,*boot=efi+bps;
    bool dual=!cd&&p->installed;
    const uint32_t d=cd?2:3,core=d+2,syslen=dual?SYSTEM_SECTORS/plan.unit:(p->size+bps-1)/bps;
    const uint32_t held=syslen*(dual?2:1),app=core+held,elen=(p->ebytes+bps-1)/bps;
    const uint32_t notices=app+elen, nlen=(p->notice_bytes+bps-1)/bps;
    if(held+elen+nlen>sec-reserved-2*fsz-(cd?34:3))return 0;
    b[0]=0xeb;b[1]=0x58;b[2]=0x90;memcpy(b+3,"PRUVA1  ",8);
    put16(b+11,bps);b[13]=1;put16(b+14,reserved);b[16]=2;
    put16(b+17,cd?512:0);put16(b+19,cd?sec:0);b[21]=0xf8;
    put16(b+22,cd?fsz:0);put16(b+24,63);put16(b+26,255);
    put32(b+28,cd?0:ESP_LBA/plan.unit);put32(b+32,cd?0:sec);b[510]=0x55;b[511]=0xaa;
    if(!cd) {
        put32(b+36,fsz);put32(b+44,2);put16(b+48,1);put16(b+50,6);
        put32(fat,0x0ffffff8);put32(fat+4,0x0fffffff);chain(fat,bits,2,1);
        uint8_t *fi=b+bps;put32(fi,0x41615252);put32(fi+484,0x61417272);
        put32(fi+488,sec-reserved-2*fsz-3-held-elen-nlen);put32(fi+492,notices+nlen);
        put32(fi+508,0xaa550000);
    } else put32(fat,0xfffffff8);
    uint8_t *eb=b+(cd?36:64);
    eb[0]=0x80;eb[2]=0x29;memcpy(eb+3,p->uuid,4);
    memcpy(eb+7,"PRUVA      ",11);memcpy(eb+18,cd?"FAT16   ":"FAT32   ",8);
    if(!cd) memcpy(b+6*bps,b,2*bps);
    chain(fat,bits,d,1);chain(fat,bits,d+1,1);chain(fat,bits,core,syslen);chain(fat,bits,app,elen);chain(fat,bits,notices,nlen);
    if(dual)chain(fat,bits,core+syslen,syslen);
    memcpy(fat+fsz*bps,fat,fsz*bps);
    dirent(root,"PRUVA      ",8,0,0);dirent(root+32,"EFI        ",16,d,0);
    dirent(root+64,"PRUVA   SYS",0x24,core,dual?MAX_PAYLOAD:p->size);
    if(dual)dirent(root+128,"PRUVA   BAK",0x26,core+syslen,MAX_PAYLOAD);
    dirent(root+96,"LISANS  TXT",32,notices,p->notice_bytes);
    dirent(efi,".          ",16,d,0);dirent(efi+32,"..         ",16,0,0);
    dirent(efi+64,"BOOT       ",16,d+1,0);
    dirent(boot,".          ",16,d+1,0);dirent(boot+32,"..         ",16,d,0);
    dirent(boot+64,"BOOTX64 EFI",32,app,p->ebytes);
    return (uint32_t)(boot+bps-b);
}
void share_boot(uint8_t *b,const uint8_t *uuid,DiskPlan plan){
    memset(b,0,512);
    b[0]=0xeb;b[1]=0x3c;b[2]=0x90;
    memcpy(b+3,"PRUVA1  ",8);put16(b+11,512*plan.unit);b[13]=plan.cluster/plan.unit;
    put16(b+14,1);b[16]=2;put16(b+17,512);
    uint32_t size=plan.length/plan.unit;
    if(size>65535)put32(b+32,size);else put16(b+19,size);
    b[21]=0xf8;put16(b+22,SHARE_FAT/plan.unit);put16(b+24,63);put16(b+26,255);
    put32(b+28,plan.share/plan.unit);
    b[36]=0x80;b[38]=0x29;memcpy(b+39,uuid+8,4);
    memcpy(b+43,"PRUVAPAY   ",11);memcpy(b+54,"FAT16   ",8);
    b[62]=0xf4;b[63]=0xeb;b[64]=0xfd;
    b[510]=0x55;b[511]=0xaa;
}
bool layout_build(Layout *out,const Payload *p,uint64_t sectors,const uint8_t *uid) {
    return layout_build_plan(out,p,layout_plan(sectors,512),uid,1);
}
bool layout_build_plan(Layout *out,const Payload *p,DiskPlan plan,const uint8_t *uid,unsigned count){
    if(!out||!valid_plan(plan)||!payload_ok(p)||!count||count>plan_limit(plan)||(!uid&&(count!=1||plan.unit!=1)))return false;
    uint64_t sectors=plan.sectors/plan.unit;
    uint32_t bps=plan.unit*512;
    memset(out,0,sizeof *out);
    Payload *h=&out->header;
    *h=*p;
    h->installed=uid!=NULL;
    if(uid)memcpy(h->uuid,uid,16);
    h->head_crc=crc32(h,offsetof(Payload,head_crc));
    uint8_t *f=out->front,*t=out->tail;
    /* The BIOS stage uses 512-byte INT 13h reads. On 4Kn keep a
     * protective MBR without boot code and only the maintenance marker. */
    if(plan.unit==1){
        memcpy(f,(const uint8_t*)p+p->mbr,512);
        memcpy(f+plan.bios*512,(const uint8_t*)p+p->bios,STAGE_BYTES);
    }
    f[510]=0x55;f[511]=0xaa;
    if(uid){
        memcpy(f+plan.bios*512+32,uid,16);
        put32(f+plan.bios*512+BOOT_MARK_OFF,BOOT_MARK);
    }
    memcpy(f+440,h->uuid,4);
    f[447]=0;f[448]=2;f[450]=0xee;
    f[451]=0xff;f[452]=0xff;f[453]=0xff;
    put32(f+454,1);put32(f+458,sectors>0xffffffffu?0xffffffffu:sectors-1);
    parts(f+2*bps,h->uuid,uid!=NULL,plan,count);
    memcpy(t,f+2*bps,16384);
    uint32_t crc=crc32(t,16384);
    gpt(f+bps,plan,false,h->uuid,crc);gpt(t+16384,plan,true,h->uuid,crc);
    share_boot(out->share,h->uuid,plan);
    put32(out->share+bps,0xfffffff8);
    put32(out->share+(plan.unit+SHARE_FAT)*512,0xfffffff8);
    dirent(out->share+plan.dir*512,"PRUVAPAY   ",8,0,0);
    return esp(f+ESP_LBA*512,h,false,plan)==(plan.system-ESP_LBA)*512;
}
bool layout_cd(uint8_t *fat,const Payload *p) {
    if(!payload_ok(p))return false;
    memset(fat,0,CD_ESP_SECTORS*512);
    uint32_t at=esp(fat,p,true,layout_plan(DISK_MIN,512));
    if(!at||at+p->size+(p->mbr-p->efi)>CD_ESP_SECTORS*512)return false;
    memcpy(fat+at,p,p->size);
    memcpy(fat+at+p->size,(const uint8_t*)p+p->efi,p->mbr-p->efi);
    return true;
}

/* Maintenance is supported only for our exact pair of reserved FAT files.
 * Reconstruct FATs using the installed loader and notice lengths. Directory
 * timestamps and the free-space hint can change after an external mount.
 * EKRAN.TXT is the single optional root-level configuration file. */
static uint32_t get32_(const uint8_t *v){uint32_t n;memcpy(&n,v,4);return n;}
static bool same_entry(const uint8_t *a,const uint8_t *b){
    return !memcmp(a,b,12)&&!memcmp(a+20,b+20,2)&&!memcmp(a+26,b+26,6);
}
bool system_directory(const uint8_t *data,uint8_t *expected,const uint8_t uid[16],DiskPlan plan){
    if(!valid_plan(plan))return false;
    const unsigned bps=plan.unit*512,front=(plan.system-ESP_LBA)*512;
    const unsigned fat_at=32*bps,root_at=front-3*bps;
    const uint8_t *root=data+root_at,*fat=data+fat_at;
    uint8_t *reference=expected+root_at;
    Payload p={.installed=1,.ebytes=get32_(root+2*bps+64+28),.notice_bytes=get32_(root+96+28)};
    if(!p.ebytes||p.ebytes>(4u<<20)||!p.notice_bytes||p.notice_bytes>(8u<<20))return false;
    memcpy(p.uuid,uid,16);
    memset(expected,0,front);
    if(esp(expected,&p,false,plan)!=front||
       memcmp(data,expected,bps)||memcmp(data+6*bps,expected+6*bps,bps))return false;
    for(int folder=0;folder<3;folder++){
        int count=folder?3:5;
        for(int i=0;i<count;i++){
            int offset=folder*bps+i*32;
            if(!same_entry(root+offset,reference+offset))return false;
        }
        unsigned i=folder*bps+count*32;
        bool video=false;
        for(;i<(unsigned)(folder+1)*bps;i+=32){
            const uint8_t *v=root+i;
            if(!v[0])break;
            if(v[0]==0xe5)continue;
            if(folder||video||memcmp(v,"EKRAN   TXT",11)||(v[11]&~0x27)||
               !get32_(v+28)||get32_(v+28)>512)return false;
            uint32_t cluster=(get32_(v+20)<<16)|(get32_(v+26)&0xffff);
            if(cluster<5+2*SYSTEM_SECTORS/plan.unit+(p.ebytes+bps-1)/bps+(p.notice_bytes+bps-1)/bps||
               cluster>=plan.esp/plan.unit-(root_at/bps)+2)return false;
            video=true;
            put32(expected+fat_at+cluster*4,0x0fffffff);
        }
    }
    if(memcmp(fat,fat+plan.fat*512,plan.fat*512))return false;
    /* All allocated clusters, including the two end markers, must match.
     * Treat a dirty filesystem as unsafe to maintain. */
    return !memcmp(fat,expected+fat_at,plan.fat*512);
}
