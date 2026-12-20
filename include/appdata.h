#pragma once
#include "pva_file.h"
#include "fs.h"

/* Managed by the desktop, indexed only by exact program content. Programs
 * cannot supply a name, lookup key, path or pointer in this interface. */
enum { APP_DATA_MAX=32 };
typedef struct PACK {
    u8 id[32];
    char name[FS_NAME];
    u32 length;
} AppRecord;
_Static_assert(sizeof(AppRecord)==108,"PVA record header");
int appdata_count(void);
bool appdata_info(int index,AppRecord *out);
u32 appdata_read(const u8 id[32],void *output);
bool appdata_write(const u8 id[32],const char *name,const void *source,u32 bytes);
bool appdata_delete(const u8 id[32]);
void appdata_hash(const void *binary,size_t bytes,u8 id[32]);
