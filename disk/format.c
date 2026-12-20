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

static void parts(uint8_t *t,const uint8_t *u,bool installed,uint64_t sectors,unsigned count) {
    memcpy(t,esp_type,16);memcpy(t+16,u,16);t[16]^=1;
    put64(t+32,ESP_LBA);put64(t+40,DATA_LBA-1);wide(t+56,"Pruva EFI");
    if(installed){
        t+=128;
        memcpy(t,data_type,16);memcpy(t+16,u,16);t[16]^=2;
        put64(t+32,DATA_LBA);put64(t+40,DATA_LBA+DATA_SECTORS-1);
        wide(t+56,"Pruva Data");
    }
    t+=128;
    memcpy(t,exchange_type,16);memcpy(t+16,u,16);t[16]^=3;
    put64(t+32,SHARE_LBA);put64(t+40,SHARE_LBA+share_sectors(sectors)-1);
    wide(t+56,"Pruva Paylasim");
    if(installed&&sectors>=STORE_MIN){
        t+=128;
        memcpy(t,data_type,16);t[15]=2;memcpy(t+16,u,16);t[16]^=4;
        put64(t+32,store_lba(sectors));put64(t+40,profile_end(sectors,count,0)-1);
        wide(t+56,"Pruva Store");
        for(unsigned i=1;i<count;i++){
            t+=128;
            memcpy(t,data_type,16);t[15]=3;memcpy(t+16,u,16);t[16]^=4+i;
            put64(t+32,profile_data(sectors,count,i));put64(t+40,profile_end(sectors,count,i)-1);
            char title[]="Pruva Profile 2";
            title[sizeof title-2]='1'+i;wide(t+56,title);
        }
    }
}
static void gpt(uint8_t *h,uint64_t n,bool backup,const uint8_t *id,uint32_t crc) {
    memcpy(h,"EFI PART",8);put32(h+8,65536);put32(h+12,92);
    put64(h+24,backup?n-1:1);put64(h+32,backup?1:n-1);
    put64(h+40,34);put64(h+48,n-34);memcpy(h+56,id,16);
    put64(h+72,backup?n-33:2);put32(h+80,128);put32(h+84,128);
    put32(h+88,crc);put32(h+16,crc32(h,92));
}

unsigned layout_profiles(const uint8_t *front){
    unsigned count=1;
    while(count<PROFILE_MAX&&front[1024+128*(count+3)])count++;
    return count;
}
/* Compare the disk to the entire layout we know how to write, including
 * the backup table. Checking the first table's CRC alone can miss a change
 * in usable LBAs, an added partition or an inconsistent backup. */
bool gpt_matches(const uint8_t *front,const uint8_t *tail,const uint8_t *uuid,
                 uint64_t sectors,bool before_mbr){
    if(sectors<DISK_MIN||!front||!tail||!uuid)return false;
    uint8_t table[16384]={0},a[512]={0},b[512]={0};
    if(before_mbr){
        if(memcmp(front,a,512))return false;
    }else{
        uint8_t m[66]={0};
        m[2]=2;m[4]=0xee;m[5]=m[6]=m[7]=0xff;
        put32(m+8,1);put32(m+12,sectors>0xffffffffu?0xffffffffu:sectors-1);
        m[64]=0x55;m[65]=0xaa;
        if(memcmp(front+446,m,sizeof m))return false;
    }
    unsigned count=layout_profiles(front);
    if(count>profile_limit(sectors))return false;
    parts(table,uuid,true,sectors,count);
    if(memcmp(table,front+1024,sizeof table)||memcmp(table,tail,sizeof table))return false;
    uint32_t crc=crc32(table,sizeof table);
    gpt(a,sectors,false,uuid,crc);
    gpt(b,sectors,true,uuid,crc);
    return !memcmp(a,front+512,512)&&!memcmp(b,tail+sizeof table,512);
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
 * El Torito 16-bit size limit. Fixed disks use a 64 MiB FAT32 ESP. */
static uint32_t esp(uint8_t *b,const Payload *p,bool cd) {
    const int bps=512,reserved=cd?1:32,fsz=cd?240:FAT32_SIZE,bits=cd?16:32;
    const uint32_t sec=cd?CD_ESP_SECTORS:ESP_SECTORS;
    uint8_t *fat=b+bps*reserved,*root=fat+fsz*2*bps;
    uint8_t *efi=root+(cd?32:1)*bps,*boot=efi+bps;
    bool dual=!cd&&p->installed;
    const uint32_t d=cd?2:3,core=d+2,syslen=dual?SYSTEM_SECTORS:sectors_for(p->size);
    const uint32_t held=syslen*(dual?2:1),app=core+held,elen=sectors_for(p->ebytes);
    const uint32_t notices=app+elen, nlen=sectors_for(p->notice_bytes);
    if(held+elen+nlen>sec-reserved-2*fsz-(cd?34:3))return 0;
    b[0]=0xeb;b[1]=0x58;b[2]=0x90;memcpy(b+3,"PRUVA1  ",8);
    put16(b+11,bps);b[13]=1;put16(b+14,reserved);b[16]=2;
    put16(b+17,cd?512:0);put16(b+19,cd?sec:0);b[21]=0xf8;
    put16(b+22,cd?fsz:0);put16(b+24,63);put16(b+26,255);
    put32(b+28,cd?0:ESP_LBA);put32(b+32,cd?0:sec);b[510]=0x55;b[511]=0xaa;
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
    return (uint32_t)(boot+512-b);
}
void share_boot(uint8_t *b,const uint8_t *uuid,uint64_t sectors){
    memset(b,0,512);
    b[0]=0xeb;b[1]=0x3c;b[2]=0x90;
    memcpy(b+3,"PRUVA1  ",8);put16(b+11,512);b[13]=share_cluster(sectors);
    put16(b+14,1);b[16]=2;put16(b+17,512);
    uint32_t size=share_sectors(sectors);
    if(size>65535)put32(b+32,size);else put16(b+19,size);
    b[21]=0xf8;put16(b+22,SHARE_FAT);put16(b+24,63);put16(b+26,255);
    put32(b+28,SHARE_LBA);
    b[36]=0x80;b[38]=0x29;memcpy(b+39,uuid+8,4);
    memcpy(b+43,"PRUVAPAY   ",11);memcpy(b+54,"FAT16   ",8);
    b[62]=0xf4;b[63]=0xeb;b[64]=0xfd;
    b[510]=0x55;b[511]=0xaa;
}
bool layout_build(Layout *out,const Payload *p,uint64_t sectors,const uint8_t *uid) {
    return layout_build_profiles(out,p,sectors,uid,1);
}
bool layout_build_profiles(Layout *out,const Payload *p,uint64_t sectors,const uint8_t *uid,unsigned count){
    if(!out||sectors<DISK_MIN||!payload_ok(p)||!count||count>profile_limit(sectors)||(!uid&&count!=1))return false;
    memset(out,0,sizeof *out);
    Payload *h=&out->header;
    *h=*p;
    h->installed=uid!=NULL;
    if(uid)memcpy(h->uuid,uid,16);
    h->head_crc=crc32(h,offsetof(Payload,head_crc));
    uint8_t *f=out->front,*t=out->tail;
    memcpy(f,(const uint8_t*)p+p->mbr,512);
    memcpy(f+BIOS_LBA*512,(const uint8_t*)p+p->bios,STAGE_BYTES);
    if(uid){
        memcpy(f+BIOS_LBA*512+32,uid,16);
        put32(f+BIOS_LBA*512+BOOT_MARK_OFF,BOOT_MARK);
    }
    memcpy(f+440,h->uuid,4);
    f[447]=0;f[448]=2;f[450]=0xee;
    f[451]=0xff;f[452]=0xff;f[453]=0xff;
    put32(f+454,1);put32(f+458,sectors>0xffffffffu?0xffffffffu:sectors-1);
    parts(f+1024,h->uuid,uid!=NULL,sectors,count);
    memcpy(t,f+1024,16384);
    uint32_t crc=crc32(t,16384);
    gpt(f+512,sectors,false,h->uuid,crc);gpt(t+16384,sectors,true,h->uuid,crc);
    share_boot(out->share,h->uuid,sectors);
    put32(out->share+512,0xfffffff8);
    put32(out->share+(1+SHARE_FAT)*512,0xfffffff8);
    dirent(out->share+SHARE_DIR*512,"PRUVAPAY   ",8,0,0);
    return esp(f+ESP_LBA*512,h,false)==(SYS_LBA-ESP_LBA)*512;
}
bool layout_cd(uint8_t *fat,const Payload *p) {
    if(!payload_ok(p))return false;
    memset(fat,0,CD_ESP_SECTORS*512);
    uint32_t at=esp(fat,p,true);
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
bool system_directory(const uint8_t *data,uint8_t *expected,const uint8_t uid[16]){
    const unsigned fat_at=32*512,root_at=SYSTEM_FRONT-3*512;
    const uint8_t *root=data+root_at,*fat=data+fat_at;
    uint8_t *reference=expected+root_at;
    Payload p={.installed=1,.ebytes=get32_(root+1024+64+28),.notice_bytes=get32_(root+96+28)};
    if(!p.ebytes||p.ebytes>(4u<<20)||!p.notice_bytes||p.notice_bytes>(8u<<20))return false;
    memcpy(p.uuid,uid,16);
    memset(expected,0,SYSTEM_FRONT);
    if(esp(expected,&p,false)!=SYSTEM_FRONT||
       memcmp(data,expected,512)||memcmp(data+6*512,expected+6*512,512))return false;
    for(int folder=0;folder<3;folder++){
        int count=folder?3:5;
        for(int i=0;i<count;i++){
            int offset=folder*512+i*32;
            if(!same_entry(root+offset,reference+offset))return false;
        }
        unsigned i=folder*512+count*32;
        bool video=false;
        for(;i<(unsigned)(folder+1)*512;i+=32){
            const uint8_t *v=root+i;
            if(!v[0])break;
            if(v[0]==0xe5)continue;
            if(folder||video||memcmp(v,"EKRAN   TXT",11)||(v[11]&~0x27)||
               !get32_(v+28)||get32_(v+28)>512)return false;
            uint32_t cluster=(get32_(v+20)<<16)|(get32_(v+26)&0xffff);
            if(cluster<5+2*SYSTEM_SECTORS+sectors_for(p.ebytes)+sectors_for(p.notice_bytes)||
               cluster>=ESP_SECTORS-(root_at/512)+2)return false;
            video=true;
            put32(expected+fat_at+cluster*4,0x0fffffff);
        }
    }
    if(memcmp(fat,fat+FAT32_SIZE*512,FAT32_SIZE*512))return false;
    /* All allocated clusters, including the two end markers, must match.
     * Treat a dirty filesystem as unsafe to maintain. */
    return !memcmp(fat,expected+fat_at,FAT32_SIZE*512);
}
