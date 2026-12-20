#pragma once
#include "storage.h"
/* Mutating block access is private to the volume writer and installer. */
bool volume_write(Drive *d,u64 lba,u32 count,const void *data);
bool volume_verify(Drive *d,u64 lba,u32 count,const void *data);
bool disk_tables(Drive *d,const u8 uuid[16],bool before_mbr);
bool disk_partitioned(Drive *d,const u8 uuid[16],bool before_mbr);
