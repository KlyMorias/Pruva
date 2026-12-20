#pragma once
#include "task.h"
#include "paper_packet.h"
/* Document worker life cycle. Its output is read only while suspended. */
enum { DOCUMENT_INDEX=1,DOCUMENT_PAGE=2,DOCUMENT_READ=3,DOCUMENT_BUSY=4,
       DOCUMENT_CHANGE=-20,DOCUMENT_TASK=-21 };
typedef struct {
    Task task;
    u8 *memory;
    PaperJob job;
    u16 size[PAPER_PAGES][2];
    int id,pages,step;
    u32 revision,copied;
    const u32 *picture;
    const PaperPage *page;
} Document;
bool document_item(int id);
int document_open(Document *d,int id);
int document_page(Document *d,int number,int w,int h,int angle);
int document_poll(Document *d);
void document_close(Document *d);
