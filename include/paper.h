#pragma once
#include "base.h"
/* Passive PDF rendering, with no network, file operators, actions or scripting.
 * All per-document and per-page allocations belong to the caller's arena. */
enum {
    PAPER_BYTES=8*1024*1024, PAPER_PIXELS=3600*1024, PAPER_MAX_SIDE=4096,
    PAPER_LETTERS=24576, PAPER_PAGES=2048,
    PAPER_OK=0,PAPER_FORMAT=-1,PAPER_LOCKED=-2,PAPER_MEMORY=-3,
    PAPER_LIMIT=-4,PAPER_UNSUPPORTED=-5,PAPER_NO_PAGE=-6
};
enum {
    OMIT_FONT=1,OMIT_IMAGE=2,OMIT_EFFECT=4,OMIT_TEXT=8,OMIT_CLIP=16,OMIT_OBJECT=32
};
typedef struct { u32 code;u16 x,y,w,h; } PaperLetter;
typedef struct {
    u32 page,pages,width,height,count,omitted;
    PaperLetter text[PAPER_LETTERS];
} PaperPage;
typedef struct Book Book;
int paper_open(Book **out,const void *file,u32 size,void *arena,u32 capacity);
bool paper_bold(Book *book,const u8 *font,u32 size);
int paper_count(const Book *book);
bool paper_size(const Book *book,int page,int *width,int *height);
int paper_render(Book *book,int page,int rotation,const u8 *font,u32 font_size,
                 u32 *image,int width,int height,PaperPage *result);
static inline bool paper_header(const u8 *p,u32 size){
    return p&&size>=8&&!memcmp(p,"%PDF-",5)&&(p[5]=='1'||p[5]=='2')&&p[6]=='.'&&p[7]>='0'&&p[7]<='9';
}
