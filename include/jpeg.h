#pragma once
#include "base.h"
enum { JPEG_BYTES=8*1024*1024, JPEG_PIXELS=16*1024*1024 };
static inline bool jpeg_header(const u8 *p,u32 n){
    return p&&n>=4&&p[0]==255&&p[1]==216&&p[2]==255;
}
typedef struct {
    int width,height,orientation;
    bool progressive;
} JpegInfo;
/* With no destination, the full entropy stream is still checked. Decoding
 * fits and orients into a caller-owned opaque RGB buffer. The source is
 * never modified. */
bool jpeg_decode(const u8 *p,u32 n,u32 *out,int w,int h,JpegInfo *info);
bool jpeg_size(const u8 *data,u32 n,JpegInfo *info);
bool jpeg_scaled(const u8 *data,u32 n,u32 *out,int w,int h);
