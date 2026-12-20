#ifndef PRUVA_BOOT_H
#define PRUVA_BOOT_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* Shared by our two loaders, the freestanding kernel and the media builder.
 * All offsets into the payload are relative to byte zero of PRUVA.SYS. */
enum {
    ARENA_MIN_MIB = 128, ARENA_MIB = 512, BOOT_INFO_OFF = 0x500000, PAYLOAD_OFF = 0x600000,
    MAX_PAYLOAD = 24 * 1024 * 1024, MAX_KERNEL = 4 * 1024 * 1024,
    HEAP_OFF = 32 * 1024 * 1024,
    ESP_LBA = 2048, ESP_SECTORS = 131072, DATA_LBA = ESP_LBA + ESP_SECTORS,
    FAT32_SIZE = 1024, SYS_LBA = ESP_LBA + 32 + 2 * FAT32_SIZE + 3,
    /* Installed disks reserve two 24 MiB FAT files. New images fit
     * without changing a single FAT, directory or user-data sector. */
    SYSTEM_SECTORS = MAX_PAYLOAD / 512, BACKUP_LBA = SYS_LBA + SYSTEM_SECTORS,
    LOADER_LBA = BACKUP_LBA + SYSTEM_SECTORS,
    BIOS_LBA = 34, STAGE_BYTES = 4096, BOOT_MARK_OFF = 60, BOOT_MARK = 0x32524150,
    DISK_MIN = 262144, /* 128 MiB */
    PRUVA_MAGIC = 0x32565250
};

/* Render into a bounded logical workspace even on high-DPI GOP panels.
 * Mode selection and the compositor must agree on the safe scale range. */
static inline int display_minimum(uint32_t width,uint32_t height){
    if(width<800||height<600||width>3840||height>2400)return 0;
    for(int scale=100;scale<=200;scale+=25){
        uint32_t w=width*100/scale,h=height*100/scale;
        if(w>=800&&h>=600&&w<=2560&&h<=1600&&w*h<=1920*1200)return scale;
    }
    return 0;
}

typedef struct {
    uint32_t magic;           /*  0 */
    uint32_t efi;             /*  4 */
    uint64_t framebuffer;     /*  8 */
    uint32_t width;           /* 16 */
    uint32_t height;          /* 20 */
    uint32_t pitch;           /* 24, pixels */
    uint32_t rgb;             /* 28, low byte red */
    uint64_t rsdp;            /* 32 */
    uint64_t memory_bytes;    /* 40 */
    uint64_t arena;           /* 48 */
    uint64_t startup_page;    /* 56, reserved AP rendezvous page or 0 */
    uint64_t fb_bytes;        /* 64 */
    uint32_t arena_mib;       /* 72 */
    uint32_t recovery;        /* 76, booted from PRUVA.BAK */
} BootInfo;

typedef struct {
    uint32_t magic, size, kernel, kbytes;
    uint32_t assets, abytes, efi, ebytes;
    uint32_t mbr, bios, installed, version;
    uint8_t uuid[16];
    uint32_t notices, notice_bytes;
    uint32_t checksum, head_crc;
    uint8_t pad[432];
} Payload;
_Static_assert(offsetof(Payload,checksum)==72,"BIOS checksum offset");
_Static_assert(sizeof(Payload)==512, "payload format");
_Static_assert(offsetof(BootInfo,arena)==48, "BIOS ABI");
static inline uint32_t crc32_more(uint32_t previous,const void *buf, size_t len) {
    const uint8_t *p = buf;
    uint32_t table[256];
    for (int i=0;i<256;i++) {
        uint32_t v=i;
        for (int j=0;j<8;j++) v=(v>>1)^(0xedb88320u&-(v&1));
        table[i]=v;
    }
    uint32_t c = ~previous;
    for (;len;len--) c=(c>>8)^table[(c^*p++)&255];
    return ~c;
}
static inline uint32_t crc32(const void *buf, size_t len) {
    return crc32_more(0,buf,len);
}
static inline bool valid_header(const Payload *p){
    return p->magic==PRUVA_MAGIC && p->size<=MAX_PAYLOAD && p->size>=512 &&
        p->kernel==512 && p->kbytes && p->kbytes<=MAX_KERNEL &&
        p->kbytes<=p->size-512 && p->version==2 &&
        p->head_crc==crc32(p,offsetof(Payload,head_crc));
}
#endif
