#pragma once
#include "fs.h"
enum { CHUNK_SECTORS=FS_CHUNK/512+1 };
/* Metadata is published by the usual two-generation transaction. */
void store_reset(void);
void store_commit(void);
void store_snapshot(State *disk_state);
bool store_validate(const Drive *d,const State *tree,bool portable);
/* Hold already staged replacement extents out of first-fit allocation. */
void store_protect(const Extent *staged);
bool store_idle(void);
u32 store_stride(const Drive *d);
bool fs_check_committed(void);
bool store_write(int id,u32 bytes,FsReader read,void *context,Extent *out);
const u8 *store_all(int id);
bool store_read(int id,u32 offset,u8 *dest,u32 bytes);
u8 *store_stage(void);
const VaultKey *fs_volume_key(void);

#include <bearssl.h>
/* One background transaction can coexist with synchronous writes. It
 * reserves space without exposing a directory entry until publication. */
typedef struct {
    Drive *owner;
    u32 bytes,index;
    Extent file;
    br_sha256_context hash;
    const VaultKey *replacement; /* only for an authenticated key change */
    bool failed;
} StoreTxn;
bool store_begin(StoreTxn *t,u32 bytes,bool background);
/* Relocations use an exact, independently range-checked destination. */
bool store_relocate(StoreTxn *t,u32 bytes,u64 lba);
bool store_advance(StoreTxn *t,FsReader source,void *context);
bool store_finish(StoreTxn *t,Extent *e);
void store_cancel(StoreTxn *t);
int fs_switch_password(State *next,const VaultKey *key);
bool fs_adopt(int id,u32 bytes,const Extent *e);
