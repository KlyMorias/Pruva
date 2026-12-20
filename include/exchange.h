#ifndef PRUVA_EXCHANGE_H
#define PRUVA_EXCHANGE_H
#include "fs.h"

enum { EXFAT=64, FAT_LIST_MAX=512, EXCHANGE_LIMIT=8*1024*1024 };
typedef struct {
    Drive *disk;
    u64 start,sectors,fat,root_dir,data;
    u32 root_sectors,root_cluster,clusters,per_cluster;
    u8 bits;
    char label[48];
    u32 bitmap,bitmap_page,bitmap_cluster,bitmap_index;
    u8 bitmap_cache[512];
    u64 cache_sector;
    u8 cache[512];
} Fat;
typedef struct {
    char name[FS_NAME];
    u32 first,bytes;
    bool directory,contiguous;
    u32 initialized;
} FatItem;
bool fat_occupied(const u8 *root,int entries,const char *name);
int fat_portable_name(const u8 *root,int entries,const char *source,const char *ext,char out[FS_NAME]);
bool fat_write_long(u8 *entries,int parts,const char *name,const char *alias);
const char *exchange_last_name(void);
bool fat_mount(Fat *v,Drive *d,u64 start,u64 count);
bool fat_find(Fat *v,Drive *d);
int fat_list(Fat *v,const FatItem *dir,FatItem *items,int capacity,bool *truncated);
typedef struct {
    Fat *v;
    u32 cluster,left,within,initialized;
    bool contiguous;
} FatStream;
bool fat_stream_begin(FatStream *s,Fat *v,const FatItem *item);
bool fat_stream_read(void *stream,u8 *dest,u32 bytes);
bool fat_read(Fat *v,const FatItem *item,u8 *dest,u32 limit);
/* Classify already staged bytes without transcoding. The caller supplies
 * a NUL sentinel at buf[n]. Unrecognised contents remain opaque bytes. */
int exchange_detect(const char *name,const u8 *buf,u32 n);
int exchange_kind(const char *name);
const char *exchange_import(Fat *v,const FatItem *item,int *saved);
bool exchange_busy(void);
/* Includes unrelated staging, such as browser downloads. Only the
 * exchange UI should use exchange_busy() to drive its own progress. */
bool transfer_busy(void);
u32 exchange_percent(void);
const char *exchange_begin(Fat *v,const FatItem *item,int *saved);
const char *exchange_continue(int *saved);
void exchange_cancel(void);
const char *exchange_export_begin(int id);
const char *exchange_export_step(char result[13]);
const char *exchange_outgoing(void);
const char *exchange_export(int id,char result[13]);
#endif

/* Import selected files and visible subdirectories in a single publication.
 * Nothing is attached to the live tree until all streams have finished. */
const char *exchange_group(Fat *source,const FatItem *items,const bool *selection,int count);
const char *exchange_group_name(void);
