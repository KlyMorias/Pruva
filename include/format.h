#ifndef PRUVA_FORMAT_H
#define PRUVA_FORMAT_H
#include "boot.h"
enum {
    PROFILE_MAX=4, HEAD_SECTORS=SYS_LBA, TAIL_SECTORS=33, CD_ESP_SECTORS=61440, DATA_SECTORS=65536,
    SHARE_LBA=DATA_LBA+DATA_SECTORS, SHARE_SECTORS=57344,
    STORE_LBA=DISK_MIN, STORE_MIN=DISK_MIN+32768,
    SHARE_FAT=224, SHARE_DIR=1+2*SHARE_FAT, SHARE_FRONT=SHARE_DIR+32
};
_Static_assert(SHARE_LBA+SHARE_SECTORS+TAIL_SECTORS<DISK_MIN,"FAT share fits minimum disk");
typedef struct {
    uint8_t front[HEAD_SECTORS*512];
    uint8_t tail[TAIL_SECTORS*512];
    uint8_t share[SHARE_FRONT*512];
    Payload header;
} Layout;
bool layout_build(Layout *out, const Payload *payload, uint64_t sectors, const uint8_t *installed_id);
/* FAT32 boot files must be contiguous and unshared before maintenance. */
enum { SYSTEM_FRONT=(SYS_LBA-ESP_LBA)*512 };
bool system_directory(const uint8_t *data,uint8_t *expected,const uint8_t uid[16]);
bool layout_build_profiles(Layout *out,const Payload *payload,uint64_t sectors,const uint8_t *installed_id,unsigned profiles);
unsigned layout_profiles(const uint8_t *front);
bool layout_cd(uint8_t *fat, const Payload *p);
bool payload_shape(const Payload *p);
bool payload_ok(const Payload *p);
bool gpt_matches(const uint8_t *front,const uint8_t *tail,const uint8_t *uuid,
                 uint64_t sectors,bool before_mbr);
/* Keep the FAT16 cluster count below 65525 while letting PRUVAPAY grow
 * with the installed disk. A cluster is always a divisor of a 64KiB record.
 * 128..255 MiB: 28 MiB, 256..511: 56 MiB, ... >=4 GiB: 896 MiB. */
static inline uint32_t share_cluster(uint64_t sectors){
    uint32_t sectors_per_cluster=1;
    while(sectors_per_cluster<32&&sectors>=2*DISK_MIN*sectors_per_cluster)
        sectors_per_cluster*=2;
    return sectors_per_cluster;
}
static inline uint32_t share_sectors(uint64_t sectors){
    return SHARE_SECTORS*share_cluster(sectors);
}
static inline uint32_t store_lba(uint64_t sectors){
    return STORE_LBA+share_sectors(sectors)-SHARE_SECTORS;
}
/* In a multi-profile layout each additional GPT partition starts with
 * its own 32 MiB root pair and ends with a private immutable object store.
 * The primary retains the original data LBA. Single-profile disks keep
 * their exact historical layout, including the final 33 GPT sectors. */
static inline uint64_t profile_quota(uint64_t sectors,unsigned count){
    if(!count||count>PROFILE_MAX||sectors<STORE_MIN)return 0;
    uint64_t overhead=store_lba(sectors)+TAIL_SECTORS+(count-1)*DATA_SECTORS;
    return sectors<=overhead?0:((sectors-overhead)/count)&~2047ull;
}
static inline unsigned profile_limit(uint64_t sectors){
    if(sectors>=DISK_MIN*2)for(unsigned n=PROFILE_MAX;n>=2;n--)
        if(profile_quota(sectors,n)>=65536)return n;
    return 1;
}
static inline uint64_t profile_store(uint64_t sectors,unsigned count,unsigned index){
    return store_lba(sectors)+index*(profile_quota(sectors,count)+DATA_SECTORS);
}
static inline uint64_t profile_data(uint64_t sectors,unsigned count,unsigned index){
    return index?profile_store(sectors,count,index)-DATA_SECTORS:DATA_LBA;
}
static inline uint64_t profile_end(uint64_t sectors,unsigned count,unsigned index){
    return index+1<count?profile_data(sectors,count,index+1):sectors-TAIL_SECTORS;
}
void share_boot(uint8_t *sector,const uint8_t *uuid,uint64_t sectors);
#endif
