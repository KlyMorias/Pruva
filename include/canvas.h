#pragma once
#include "gfx.h"
#include "bitmap.h"
enum { CANVAS_AXIS=4096, CANVAS_PIXELS=2560*1024, CANVAS_STEPS=14, CANVAS_RAM=32*1024*1024 };
typedef struct {Color *data;int w,h;} Plane;
typedef struct {
    Plane frames[CANVAS_STEPS];
    int count,index;
    u32 bytes;
} Canvas;
static inline bool canvas_fits(int w,int h){
    return w>0&&w<=CANVAS_AXIS&&h>0&&h<=CANVAS_AXIS&&w*h<=CANVAS_PIXELS;
}
static inline Plane *canvas_now(Canvas *c){return &c->frames[c->index];}
static inline Plane *canvas_before(Canvas *c){return c->index?&c->frames[c->index-1]:NULL;}
void canvas_close(Canvas *c);
bool canvas_begin(Canvas *c,int w,int h,Color *image);
bool canvas_step(Canvas *c,int direction);
bool canvas_copy(Canvas *c);
bool canvas_crop(Canvas *c,Rect r);
bool canvas_rotate(Canvas *c,bool mirror);
void canvas_blocks(Plane *p,Rect r,int size);
bool canvas_fill(Canvas *c,int x,int y,Color color);
u32 canvas_bmp(const Plane *p,u8 *out,u32 capacity);
u32 canvas_png(const Plane *p,u8 *out,u32 capacity);
