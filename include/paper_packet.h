#pragma once
#include "paper.h"
/* Immutable supervisor request at PVA_INPUT, reply at PVA_OUTPUT. Offsets
 * are relative to the isolated worker's arena. No guest pointer is used
 * to locate a pixel buffer or text area in the supervisor. */
typedef struct {
    u32 capacity,bytes,font,font_bytes,bold,bold_bytes,image,work;
    u32 render,page,angle,width,height;
} PaperJob;
typedef struct {
    i32 status;
    u32 pages;
    u16 sizes[PAPER_PAGES][2];
    PaperPage page;
} PaperReply;
