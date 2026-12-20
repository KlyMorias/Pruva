#ifndef PRUVA_FORMAT_H
#define PRUVA_FORMAT_H
#include "boot.h"
enum {
    PROFILE_MAX=4, HEAD_SECTORS=SYS_LBA, TAIL_SECTORS=33, CD_ESP_SECTORS=61440, DATA_SECTORS=65536,
    SHARE_LBA=DATA_LBA+DATA_SECTORS, SHARE_SECTORS=57344,
    STORE_LBA=DISK_MIN, STORE_MIN=DISK_MIN+32768,
    SHARE_FAT=224, SHARE_DIR=1+2*SHARE_FAT, SHARE_FRONT=SHARE_DIR+32,
    DISK_4K_MIN=384*2048, ESP_4K=272*2048, FAT_4K=68, MAX_UNIT=8,
    SYSTEM_FRONT=(SYS_LBA-ESP_LBA)*512
};
_Static_assert(SHARE_LBA+SHARE_SECTORS+TAIL_SECTORS<DISK_MIN,"FAT share fits minimum disk");
_Static_assert(32+2*FAT_4K+3<=SYSTEM_FRONT/4096,"4Kn ESP front must fit");
_Static_assert(ESP_4K/8-32-2*FAT_4K>=65525,"4Kn ESP must be FAT32");
_Static_assert(FAT_4K*1024>=ESP_4K/8,"4Kn FAT capacity");
typedef struct {
    uint8_t front[HEAD_SECTORS*512];
    uint8_t tail[(32+MAX_UNIT)*512];
    uint8_t share[(SHARE_FRONT+MAX_UNIT-1)*512];
    Payload header;
} Layout;
/* All positions below use 512-byte units, independent of the size exposed
 * by the drive. GPT and FAT fields are expressed in native logical blocks.
 * 512n/512e installations keep the original byte-for-byte layout. A 4Kn
 * FAT32 volume needs at least 65525 clusters of 4096 bytes each. */
typedef struct {
    uint64_t sectors;
    uint32_t unit,minimum,tail,bios,esp,fat,system,data;
    uint32_t share,length,cluster,dir,front,store;
} DiskPlan;
static inline DiskPlan layout_plan(uint64_t sectors,unsigned bytes){
    DiskPlan p={.sectors=sectors};
    if(bytes&&bytes!=512&&bytes!=4096)return p;
    bool large=bytes==4096;
    p.unit=large?8:1;
    if(sectors%p.unit){p.unit=0;return p;}
    p.minimum=large?DISK_4K_MIN:DISK_MIN;
    p.tail=32+p.unit;
    p.bios=p.tail+p.unit;
    p.esp=large?ESP_4K:ESP_SECTORS;
    p.fat=large?FAT_4K*8:FAT32_SIZE;
    p.system=ESP_LBA+35*p.unit+2*p.fat;
    p.data=ESP_LBA+p.esp;
    p.share=p.data+DATA_SECTORS;
    uint32_t scale=1;
    while(scale<32&&sectors>=2*DISK_MIN*scale)scale*=2;
    p.length=SHARE_SECTORS*scale;
    p.cluster=scale<p.unit?p.unit:scale;
    p.dir=p.unit+2*SHARE_FAT;
    p.front=p.dir+32;
    p.store=p.share+p.length+(STORE_LBA-SHARE_LBA-SHARE_SECTORS);
    return p;
}
static inline bool valid_plan(DiskPlan p){
    return p.unit&&p.sectors>=p.minimum;
}
static inline uint64_t plan_quota(DiskPlan p,unsigned count){
    if(!valid_plan(p)||!count||count>PROFILE_MAX||p.sectors<STORE_MIN)return 0;
    uint64_t overhead=p.store+p.tail+(count-1)*DATA_SECTORS;
    return p.sectors<=overhead?0:((p.sectors-overhead)/count)&~2047ull;
}
static inline unsigned plan_limit(DiskPlan p){
    if(p.sectors>=DISK_MIN*2)for(unsigned n=PROFILE_MAX;n>=2;n--)
        if(plan_quota(p,n)>=65536)return n;
    return 1;
}
static inline uint64_t plan_store(DiskPlan p,unsigned count,unsigned index){
    return p.store+index*(plan_quota(p,count)+DATA_SECTORS);
}
static inline uint64_t plan_data(DiskPlan p,unsigned count,unsigned index){
    return index?plan_store(p,count,index)-DATA_SECTORS:p.data;
}
static inline uint64_t plan_end(DiskPlan p,unsigned count,unsigned index){
    return index+1<count?plan_data(p,count,index+1):p.sectors-p.tail;
}
bool layout_build(Layout *out,const Payload *payload,uint64_t sectors,const uint8_t *installed_id);
bool layout_build_plan(Layout *out,const Payload *payload,DiskPlan plan,const uint8_t *installed_id,unsigned profiles);
unsigned layout_profiles(const uint8_t *front,DiskPlan plan);
bool layout_cd(uint8_t *fat,const Payload *p);
bool payload_shape(const Payload *p);
bool payload_ok(const Payload *p);
bool gpt_matches(const uint8_t *front,const uint8_t *tail,const uint8_t *uuid,DiskPlan plan,bool before_mbr);
bool system_directory(const uint8_t *data,uint8_t *expected,const uint8_t uid[16],DiskPlan plan);
void share_boot(uint8_t *sector,const uint8_t *uuid,DiskPlan plan);
#endif
