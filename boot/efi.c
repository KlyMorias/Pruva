/* Pruva x64 UEFI loader. This is a small PE/COFF executable built directly
 * with GCC/binutils. It contains no host C runtime or EFI library. */
#include "boot.h"
#define EFI __attribute__((ms_abi))
typedef uint64_t U;
typedef uint32_t D;
typedef uint16_t W;
typedef void *Ptr;
typedef struct { D a; W b,c; uint8_t d[8]; } Guid;
typedef struct { Guid guid; Ptr table; } Entry;
typedef struct { U hdr[3]; Ptr fn[44]; } BS;
typedef struct {
    U hdr[3]; W *vendor; D rev,pad;
    Ptr input_handle,input,output_handle,*output,error_handle,error,runtime;
    BS *boot; U count; Entry *config;
} System;
typedef struct { D rev,pad; Ptr parent,system,device; } Image;
typedef struct File File;
struct File {
    U rev;
    U(EFI *open)(File*, File**, W*, U, U);
    U(EFI *close)(File*);
    Ptr del;
    U(EFI *read)(File*, U*, Ptr);
};
typedef struct SFS SFS;
struct SFS { U rev; U(EFI *volume)(SFS*,File**); };
typedef struct { D version,w,h,format,red,green,blue,reserved,stride; } GInfo;
typedef struct { D n,current; GInfo *info; U size,addr,bytes; } Mode;
typedef struct GOP GOP;
struct GOP {
    U(EFI *query)(GOP*,D,U*,GInfo**);
    U(EFI *set)(GOP*,D);
    Ptr blt;
    Mode *mode;
};
typedef struct { D type,pad; U phys,virt,pages,attr; } Mem;
#define FN(n,...) ((U(EFI *)(__VA_ARGS__))bs->fn[n])

static Guid loaded={0x5b1b31a1,0x9562,0x11d2,{0x8e,0x3f,0x00,0xa0,0xc9,0x69,0x72,0x3b}};
static Guid fsid={0x964e5b22,0x6459,0x11d2,{0x8e,0x39,0x00,0xa0,0xc9,0x69,0x72,0x3b}};
static Guid graphics={0x9042a9de,0x23dc,0x4a38,{0x96,0xfb,0x7a,0xde,0xd0,0x80,0x51,0x6a}};
static Guid acpi={0x8868e871,0xe4f1,0x11d3,{0xbc,0x22,0x00,0x80,0xc7,0x3c,0x88,0x81}};
static Guid acpi1={0xeb9d2d30,0x2d88,0x11d3,{0x9a,0x16,0,0x90,0x27,0x3f,0xc1,0x4d}};
static Ptr volatile reloc_anchor=&loaded;
static BS *bs;
static System *sys;
static uint8_t mmap_area[262144] __attribute__((aligned(4096)));
static int eq(Guid *a,Guid *b){
    for(int i=0;i<16;i++) if(((uint8_t*)a)[i]!=((uint8_t*)b)[i])return 0;
    return 1;
}
static U error(W *msg){
    ((U(EFI *)(Ptr,W*))sys->output[1])(sys->output,msg);
    FN(28,U)(6500000);
    return 0x8000000000000001ULL;
}
static int format(GInfo *i) {
    if(i->format<=1) return i->format==0;
    if(i->format==2 && i->green==0xff00) {
        if(i->red==255 && i->blue==0xff0000) return 1;
        if(i->blue==255 && i->red==0xff0000) return 0;
    }
    return -1;
}
/* Read the first detailed preferred timing, if firmware publishes a
 * valid EDID. The timing is a preference, never a substitute for a GOP mode. */
static void preferred(D *width,D *height){
    typedef struct {D bytes;uint8_t *data;} Edid;
    static Guid active={0xbd8c1056,0x9f36,0x44ec,{0x92,0xa8,0xa6,0x33,0x7f,0x81,0x79,0x86}};
    Edid *edid=0;
    if(FN(37,Guid*,Ptr,Edid**)(&active,0,&edid)||!edid||edid->bytes<128||!edid->data)return;
    uint8_t *b=edid->data,check=0;
    const uint8_t header[]={0,255,255,255,255,255,255,0};
    for(D i=0;i<8;i++)if(b[i]!=header[i])return;
    for(D i=0;i<128;i++)check+=b[i];
    if(check||!(b[54]|b[55]))return;
    *width=b[56]|((D)(b[58]&240)<<4);
    *height=b[59]|((D)(b[61]&240)<<4);
}
/* A plain W x H request on the ESP also works on devices that omit EDID.
 * Ignore a malformed file, a missing mode, and modes rejected by firmware. */
static void screen_request(File *root,D *width,D *height){
    File *file=0;
    if(root->open(root,&file,(W*)L"\\EKRAN.TXT",1,0))return;
    uint8_t text[32];
    U n=sizeof text;
    U result=file->read(file,&n,text);file->close(file);
    if(result||n<7||n>=sizeof text)return;
    U j=n>=3&&text[0]==239&&text[1]==187&&text[2]==191?3:0;
    D value[2]={0};
    for(int i=0;i<2;i++){
        while(j<n&&text[j]==' ')j++;
        int digits=0;
        while(j<n&&text[j]>='0'&&text[j]<='9'){
            if(++digits>4)return;
            value[i]=value[i]*10+text[j++]-'0';
        }
        while(j<n&&text[j]==' ')j++;
        if(!i){if(j>=n||(text[j]!='x'&&text[j]!='X'))return;j++;}
    }
    while(j<n&&(text[j]==10||text[j]==13))j++;
    if(j==n&&display_minimum(value[0],value[1])){*width=value[0];*height=value[1];}
}
/* Some VBE-backed GOP implementations advertise a 1366-pixel scan line
 * but program the adapter at 1360. When both modes exist, prefer the
 * aligned sibling so the firmware pitch agrees with the actual hardware.
 * Do not discard native, padded panels or the only available mode. */
static D aligned_mode(GOP *g,D mode){
    GInfo *i=0;
    U bytes=0;
    if(g->query(g,mode,&bytes,&i)||!i)return mode;
    D width=i->w,height=i->h,stride=i->stride;
    FN(6,Ptr)(i);
    if(!(width&7)||!(stride&7))return mode;
    for(D m=0;m<g->mode->n;m++){
        bytes=0;i=0;
        if(g->query(g,m,&bytes,&i)||!i)continue;
        bool match=i->w==(width&~7u)&&i->h==height&&format(i)>=0&&i->stride>=i->w&&
                   !(i->stride&7)&&i->stride<=8192&&display_minimum(i->w,height);
        FN(6,Ptr)(i);
        if(match)return m;
    }
    return mode;
}
static bool setup_screen(BootInfo *bi,D width,D height) {
    GOP *g=0;
    if(FN(37,Guid*,Ptr,GOP**)(&graphics,0,&g) || !g || !g->mode)return false;
    D native_width=0,native_height=0;preferred(&native_width,&native_height);
    int best=-1;
    D mode=g->mode->current,request=(D)-1;
    for(D m=0;m<g->mode->n;m++) {
        U bytes=0;GInfo *i=0;
        if(g->query(g,m,&bytes,&i)||!i)continue;
        D w=i->w,h=i->h;
        if(display_minimum(w,h)&&format(i)>=0&&i->stride>=w&&i->stride<=8192){
            int s=display_minimum(w,h)==100?w*h/1000:2304;
            if(w*10>=h*15)s+=3000;
            if(w==1440&&h==900)s+=4000;
            if(w==1280&&h==800)s+=3200;
            if(m==g->mode->current&&w>=1360&&w*10>=h*15)s+=8000;
            if(w>=1360&&w==native_width&&h==native_height)s+=20000;
            if(w==width&&h==height)request=m;
            if(s>best){best=s;mode=m;}
        }
        FN(6,Ptr)(i);
    }
    if(best<0)return false;
    mode=aligned_mode(g,mode);
    if(request!=(D)-1)request=aligned_mode(g,request);
    if(request!=(D)-1&&(request==g->mode->current||!g->set(g,request)))mode=request;
    if(mode!=g->mode->current&&g->set(g,mode)&&!g->mode->info)return false;
    GInfo *i=g->mode->info;
    if(!i||!display_minimum(i->w,i->h)||i->stride<i->w||i->stride>8192||
       format(i)<0||!g->mode->addr||g->mode->bytes<(U)i->h*i->stride*4)return false;
    bi->width=i->w;bi->height=i->h;bi->pitch=i->stride;bi->rgb=format(i);
    bi->framebuffer=g->mode->addr;bi->fb_bytes=g->mode->bytes;return true;
}
static bool load_system(File *root,Payload *p,bool backup){
    File *file=0;
    W *name=backup?(W*)L"\\PRUVA.BAK":(W*)L"\\PRUVA.SYS";
    if(root->open(root,&file,name,1,0)||!file)return false;
    U size=512;
    bool ok=!file->read(file,&size,p)&&size==512&&valid_header(p)&&!(p->size&511)&&
            (!backup||p->installed==1||p->installed==2);
    if(ok){
        size=p->size-512;
        ok=!file->read(file,&size,p+1)&&size==p->size-512&&crc32(p+1,size)==p->checksum;
    }
    file->close(file);return ok;
}
U EFI efi_main(Ptr handle,System *st) {
    sys=st;bs=st->boot;
    FN(29,U,U,U,W*)(0,0,0,0);
    Image *img=0;SFS *fs=0;File *root=0;
    if(FN(16,Ptr,Ptr,Ptr)(handle,reloc_anchor,&img)||
       FN(16,Ptr,Ptr,Ptr)(img->device,&fsid,&fs)||fs->volume(fs,&root))
        return error((W*)L"Pruva: EFI bolumu acilamadi.\r\n");
    U base=0xffffffffu;
    D mib=ARENA_MIB;
    while(FN(2,D,D,U,U*)(1,2,mib*256,&base)){
        if(mib<=ARENA_MIN_MIB)
            return error((W*)L"Pruva: en az 128 MiB bitisik RAM gerekli.\r\n");
        base=0xffffffffu;
        mib-=mib>256?64:32;
    }
    Payload *p=(Payload*)(base+PAYLOAD_OFF);
    bool recovery=!load_system(root,p,false);
    if(recovery&&!load_system(root,p,true))
        return error((W*)L"Pruva: bozuk ortam (CRC).\r\n");
    D width=0,height=0;screen_request(root,&width,&height);
    root->close(root);
    for(D i=0;i<p->kbytes;i++) ((uint8_t*)base)[i]=((uint8_t*)p)[p->kernel+i];
    BootInfo *bi=(BootInfo*)(base+BOOT_INFO_OFF);
    for(U i=0;i<sizeof *bi;i++) ((uint8_t*)bi)[i]=0;
    bi->magic=PRUVA_MAGIC;bi->efi=1;bi->recovery=recovery;bi->arena=base;bi->arena_mib=mib;
    for(U i=0;i<st->count;i++) {
        Entry *e=st->config+i;
        if(eq(&e->guid,&acpi)||(!bi->rsdp&&eq(&e->guid,&acpi1)))bi->rsdp=(U)e->table;
    }
    /* Own the entire page before using the low-memory SIPI vector.
     * A machine without suitable low RAM still boots on the BSP. */
    U startup=0x9ffff;
    if(!FN(2,D,D,U,U*)(1,2,1,&startup)&&startup>=0x1000&&startup<=0x9f000)
        bi->startup_page=startup;
    if(!setup_screen(bi,width,height))return error((W*)L"Pruva: uyumlu 800x600-3840x2400 32-bit GOP gerekli.\r\n");
    for(int retry=0;retry<4;retry++) {
        U n=sizeof mmap_area, key=0, stride=0;D ver=0;
        if(FN(4,U*,Ptr,U*,U*,D*)(&n,mmap_area,&key,&stride,&ver)||stride<sizeof(Mem))break;
        U total=0;
        for(U i=0;i+sizeof(Mem)<=n;i+=stride) {
            Mem *m=(Mem*)(mmap_area+i);
            if(m->type>=1 && m->type<=7)total+=m->pages*4096;
        }
        bi->memory_bytes=total;
        if(!FN(26,Ptr,U)(handle,key)) {
            __asm__ volatile("cli; cld" ::: "memory");
            ((void(__attribute__((sysv_abi)) *)(BootInfo*))base)(bi);
            for(;;)__asm__ volatile("hlt");
        }
    }
    return error((W*)L"Pruva: UEFI kapatilamadi.\r\n");
}
