#pragma once
#include "base.h"
/* Bounds-checked, unhinted TrueType outlines. No font instructions run. */
typedef struct { const u8 *p;u32 size; } FontRange;
typedef struct {
    FontRange map,metrics,locations,shapes;
    u16 units,count,hcount,format;
    i16 ascent,descent,x0,y0,x1,y1;
    bool long_offsets;
} Typeface;
typedef struct {float x,y;u8 on;} OutlinePoint;
enum { TT_POINTS=4096, TT_CONTOURS=384 };
typedef struct {
    int points,contours,budget;
    OutlinePoint p[TT_POINTS];
    u16 ends[TT_CONTOURS];
} Outline;
bool typeface_open(Typeface *f,const void *bytes,u32 n);
int typeface_index(const Typeface *f,u32 code);
int typeface_width(const Typeface *f,int index);
bool typeface_outline(const Typeface *f,int index,Outline *out);
