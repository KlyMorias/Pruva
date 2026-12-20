#ifndef PRUVA_STORAGE_H
#define PRUVA_STORAGE_H
#include "base.h"
#include "pci.h"
#include "format.h"
enum { MAX_DRIVES=12, IO_SECTORS=128 };
typedef struct Drive Drive;
struct Drive {
    char model[48],serial[24],bus[12];
    u64 sectors;
    unsigned profiles; /* set after verifying both GPT copies */
    void *ctx;
    bool (*transfer)(void *ctx,u64 sector,u32 count,void *buf,bool write);
    bool (*flush)(void *ctx);
    /* Native logical block size. Public addresses still use 512-byte sectors. */
    unsigned logical_bytes;
};
static inline DiskPlan disk_plan(const Drive *d){
    return d?layout_plan(d->sectors,d->logical_bytes):(DiskPlan){0};
}
extern Drive drives[MAX_DRIVES];
extern int drive_count;
void storage_init(void);
bool disk_read(Drive *d,u64 lba,u32 count,void *data);
bool disk_flush(Drive *d);
bool disk_empty_range(Drive *d,u64 lba,u32 count);
bool disk_probe_blank(Drive *d);
bool disk_existing(Drive *d,const u8 uuid[16]);
void disk_capacity(char *s,int cap,u64 sectors);
void ata_detect(Pci *p);
void ahci_detect(Pci *p);
void virtio_block_detect(Pci *p);
void nvme_detect(Pci *p);
bool ata_identity(Drive *d,const u16 *id);
void drive_add(const Drive *d);
#endif
