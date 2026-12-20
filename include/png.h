#pragma once
#include "base.h"

static inline bool png_header(const u8 *p,u32 n){
    return p&&n>=8&&!memcmp(p,"\x89PNG\r\n\x1a\n",8);
}
/* Decode a noninterlaced PNG into an aspect-fitted, opaque RGB preview.
 * With a NULL output the entire image is still verified. */
bool png_decode(const u8 *data,u32 n,u32 *out,int width,int height);
bool png_size(const u8 *data,u32 n,int *width,int *height);
bool png_scaled(const u8 *data,u32 n,u32 *out,int w,int h);
