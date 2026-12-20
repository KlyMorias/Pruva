#pragma once
#include "base.h"

enum { CW=640, CH=360, AREA=CW*CH, BMP_BYTES=54+AREA*3 };
typedef struct PACK {
    u16 magic;
    u32 size,reserved,offset,header;
    i32 w,h;
    u16 planes,bpp;
    u32 compression,data_size,xppm,yppm,colours,important;
} Bitmap;
_Static_assert(sizeof(Bitmap)==54,"DIB header");
static inline bool bitmap_valid(const void *data,u32 n){
    if(!data||n<54)return false;
    const Bitmap *a=data;
    if(a->magic!=0x4d42||a->w<1||a->w>8192||a->h==0||a->h< -8192||a->h>8192||
       (a->bpp!=24&&a->bpp!=32)||a->planes!=1||a->compression||a->header<40||
       a->offset>n||a->offset<54||a->header>a->offset-14)return false;
    u32 row=align_up(a->w*(a->bpp/8),4);
    return (u32)abs_i(a->h)<=(n-a->offset)/row;
}
static inline Bitmap bitmap_header(int w,int h){
    return (Bitmap){.magic=0x4d42,.size=54+align_up(w*3,4)*h,.offset=54,.header=40,
                   .w=w,.h=h,.planes=1,.bpp=24,.data_size=align_up(w*3,4)*h,.xppm=3780,.yppm=3780};
}
