#pragma once
#include "task.h"
typedef struct {
    Task task;
    u32 offset,max_width,max_height;
    u8 *memory;
} Raster;
typedef struct {
    u32 *pixels;
    int width,height;
} RasterImage;
bool raster_begin(Raster *r,const void *file,u32 n,int width,int height);
void raster_end(Raster *r);
/* On a successful return the caller owns the pixels. Incomplete work
 * returns zero. Failure returns -1 and produces no bitmap. */
int raster_poll(Raster *r,RasterImage *out);
