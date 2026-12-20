#include "format.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
static uint8_t media[MAX_PAYLOAD], cd[CD_ESP_SECTORS*512];
static Layout lay;
static int used=512,last_length;
static int add(const char *path) {
    int start=used;
    FILE *f=fopen(path,"rb");assert(f);
    int n=fread(media+used,1,MAX_PAYLOAD-used,f);
    assert(n>0 && feof(f));fclose(f);
    last_length=n;
    used+= (n+511)&~511;
    assert(used<=MAX_PAYLOAD);
    return start;
}
static FILE *newfile(const char *path){FILE *f=fopen(path,"wb");assert(f);return f;}
static void writeall(FILE *f,void *p,int n){assert(fwrite(p,1,n,f)==(size_t)n);}
int main(void) {
    Payload h={.magic=PRUVA_MAGIC,.version=2,.uuid={0x10,0x1a,0x36,0x28,0x24,0xc6,0xb7,0x4d,0x9d,0x72,0x31,0x7f,0xa0,0x22,0x61,0x09}};
    h.kernel=add("core.bin");h.kbytes=used-h.kernel;
    h.assets=add("art.pack");h.abytes=used-h.assets;
    h.efi=add("BOOTX64.EFI");h.ebytes=used-h.efi;
    h.notices=add("LISANS.TXT");h.notice_bytes=last_length;
    h.mbr=add("mbr.bin");h.bios=add("bios.bin");h.size=used;
    h.checksum=crc32(media+512,used-512);
    h.head_crc=crc32(&h,offsetof(Payload,head_crc));
    memcpy(media,&h,512);
    Payload *p=(Payload*)media;
    assert(layout_build(&lay,p,DISK_MIN,NULL));
    FILE *usb=newfile("Pruva.img");
    writeall(usb,lay.front,sizeof lay.front);
    writeall(usb,media,used);writeall(usb,media+h.efi,h.mbr-h.efi);
    fseek(usb,SHARE_LBA*512,SEEK_SET);
    writeall(usb,lay.share,sizeof lay.share);
    fseek(usb,(DISK_MIN-TAIL_SECTORS)*512,SEEK_SET);
    writeall(usb,lay.tail,sizeof lay.tail);assert(!fclose(usb));
    assert(layout_cd(cd,p));
    FILE *esp=newfile("iso/efi.img");writeall(esp,cd,sizeof cd);assert(!fclose(esp));
    FILE *bios=newfile("iso/bios.img"),*loader=fopen("eltorito.bin","rb");
    assert(loader);uint8_t buf[STAGE_BYTES];assert(fread(buf,1,sizeof buf,loader)==sizeof buf);
    writeall(bios,buf,sizeof buf);writeall(bios,media,used);
    memset(buf,0,sizeof buf);for(int i=0;i<8;i++)writeall(bios,buf,sizeof buf);
    fclose(loader);assert(!fclose(bios));
    printf("Pruva | kernel %u KiB | media %u KiB | CRC %08x\n",h.kbytes/1024,h.size/1024,h.checksum);
}
