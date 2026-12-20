#pragma once
#include "apps.h"
#include "network.h"
#include "reader.h"
#include "textops.h"
#include "raster.h"

enum { MAX_TABS=6 };
typedef struct {
    bool open,queued,focus,select_all,find,find_all,pictures,preview_pending,save_pending;
    int finished,received;
    RasterImage inline_image[READER_IMAGES+1];
    int index_now,count,caret,scroll,extent,visible,reflow,redirects;
    int query_pos,saved,link;
    int control,control_caret,review_offset,review_max;
    bool control_all;
    char draft[URL_SIZE];
    char field[URL_SIZE],history[16][URL_SIZE],query[88],filename[FS_NAME];
    u32 saved_version,rate,progress_bytes;
    u64 progress_sample;
    Search match;
    const char *problem;
    Http *request;
    Response reply;
    Article *page;
    u8 *file;
    Color *preview;
    int width,height;
} WebTab;
extern WebTab *tabs[MAX_TABS],*tab;
extern int web_count;
void web_load(const char *url,bool add);
void web_add(const char *url);
void web_select(int index);
void web_remove(int index);
void web_keep_file(void);
void web_pause_file(void);
void web_pictures(void);
int web_index(void);
static inline bool loading(const WebTab *t){return t->queued||(t->reply.phase>HTTP_IDLE&&t->reply.phase<HTTP_READY);}
enum { WEB_FIELD=80,WEB_REVIEW_BACK,WEB_REVIEW_SEND };
int web_field_height(int id);
void web_field_paint(int id,Rect r);
void web_field_focus(int id,bool activate);
bool web_field_key(Event e);
void web_review_paint(Rect r);
bool web_review_event(Event e,Hit h);
