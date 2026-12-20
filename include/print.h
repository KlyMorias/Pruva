#pragma once
#include "office.h"
typedef struct {
    u8 *output;
    u32 capacity,bytes,pages,substituted;
    const u8 *font;
    u32 font_bytes;
} Publication;
bool publish_rich(Publication *doc,const char *title,const RichText *text);
bool publish_text(Publication *doc,const char *title,const char *text);
bool publish_cells(Publication *doc,const char *title,CalcTable *book,Range area);
bool publish_image(Publication *doc,const char *title,const u32 *image,int width,int height);
