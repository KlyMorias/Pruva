#pragma once
#include "office.h"
/* The editor and the PDF writer each supply a metric function for their
 * own typeface. Width is 26.6 fixed point, vertical units are integral. */
typedef struct {
    int first,end,top,width,x,height,page,number;
    bool begin;
} RichLine;
typedef int (*MeasureChar)(void *ctx,u32 ch,int run,int paragraph,int *height);
typedef struct {
    int width,height,margin,top,bottom,gap,indent;
    MeasureChar advance;
    void *context;
} RichMetrics;
typedef struct {
    RichLine *lines;
    int capacity,count,pages,words,characters;
} RichLayout;
int rich_points_for(int run,int paragraph);
bool rich_bold(int run,int paragraph);
bool rich_italic(int run,int paragraph);
bool rich_flow(RichLayout *layout,const RichText *doc,const RichMetrics *m);
int rich_line_at(const RichLayout *layout,int byte);
int rich_y_at(const RichLayout *layout,int y);
