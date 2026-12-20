#pragma once
#include "apps.h"
#include "office_job.h"
#include "flow.h"
#include "textops.h"

enum WriteAction {
    W_NEW=1,W_OPEN,W_SAVE,W_AS,W_PRINT,W_SEND,W_UNDO,W_REDO,
    W_STYLE,W_SIZE,W_TONE,W_FORMAT,W_JUSTIFY,W_LIST,W_CLEAN,W_MORE,W_BREAK,
    W_RUN,W_MENU,W_SEARCH,W_CLOSE,W_FIELD,W_NEXT,W_PREV,W_FIND_REPLACE,W_REPLACE,
    W_PAGE,W_SCROLL,W_ZOOM,W_CANCEL,W_INFO
};
enum { WRITE_HISTORY=16 };
typedef struct {
    RichText content;
    int caret,anchor;
    u16 style;
} Draft;
typedef struct {
    Draft *history[WRITE_HISTORY],*current;
    int index,count,file,format,original,flags;
    u32 revision,source_revision;
    bool pending,reflow,track,group;
    u64 save_at,typed;
    char title[FS_NAME];
    OfficeJob import;
} Manuscript;
extern Manuscript prose;
static inline Draft *draft(void){return prose.current;}
static inline RichText *article(void){return &draft()->content;}
static inline int begin_selection(void){return min(draft()->anchor,draft()->caret);}
static inline int end_selection(void){return max(draft()->anchor,draft()->caret);}
void write_position(int caret,bool extend);
void write_edit(const char *s,bool merge,bool page);
void write_format(int mask,int value);
void write_align(int mask,int value);
void write_copy(bool cut);
void write_file(int action);
bool write_attached(void);
void write_view_reset(void);
void write_view_close(void);
void write_view_tick(void);
