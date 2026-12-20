#pragma once
#include "base.h"
enum { ZIP_ENTRIES=128, ZIP_PATH=256, ZIP_DEPTH=16,
       ZIP_FILE=8<<20, ZIP_TOTAL=24<<20, ZIP_LIMIT=8<<20 };
typedef struct {
    char path[ZIP_PATH]; /* Always a relative, NUL terminated UTF-8 path. */
    u32 size,packed,checksum,local,offset,end;
    u16 method,time,date;
    bool folder;
} ZipEntry;
typedef struct {
    int count;
    u32 total,bytes;
    ZipEntry entries[ZIP_ENTRIES];
} ZipIndex;
typedef const u8 *(*ZipInput)(void *context,int index);
const char *zip_index(ZipIndex *index,const u8 *source,u32 bytes);
bool zip_unpack(const ZipIndex *index,int item,const u8 *source,u32 bytes,u8 *out,u32 capacity);
/* To create an archive, set count, path, size, folder and optionally DOS
 * time/date. Input buffers need only remain valid until the next call. */
const char *zip_pack(ZipIndex *index,ZipInput input,void *context,u8 *dest,u32 capacity);
