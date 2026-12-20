#pragma once
#include "exchange.h"

/* Disk-private staging. An image may be either a portable backup tree or
 * a re-homed PruvaFS tree. A portable tree must never be mounted. */
bool fs_image_valid(Drive *d,const State *tree,const u8 *data,bool portable);
bool fs_restore_image(u8 *image);
const char *share_backup_start(const char *name,u32 bytes);
const char *share_backup_append(const u8 *data);
enum { PVB_LIMIT=896*1024*1024, ROOT_N=(sizeof(State)+511)/512 };
bool fat_backup_begin(FatStream *s,Fat *v,const FatItem *item);
