#include "pruva.h"
#undef view
#include "worker.h"
#include "paper_packet.h"
#include "../paper/inside.h"

static u8 *const memory=(u8*)WORKER_BASE;
static Book *file;
static u32 mark;
static void *loan;
/* JPEG coefficient storage is a temporary loan from the page arena.
 * The TrueType loader interprets outlines and never executes hints. */
void *page_acquire(size_t bytes){
    if(!file||loan||!bytes||bytes>left(file))return NULL;
    mark=file->used;
    return loan=zeroed(file,bytes);
}
bool page_release(void *ptr){
    if(!loan||ptr!=loan)return false;
    file->used=mark;loan=NULL;return true;
}
static int request(const PaperJob *job,PaperReply *reply){
    if(job->capacity>WORKER_LIMIT||job->bytes>job->font||job->font>job->bold||job->bold>job->image||
       job->font_bytes>job->bold-job->font||job->bold_bytes>job->image-job->bold||job->image>job->work||
       job->work>=job->capacity||job->work-job->image<PAPER_PIXELS*4u)return PAPER_LIMIT;
    if(!job->render){
        file=NULL;
        int code=paper_open(&file,memory,job->bytes,memory+job->work,job->capacity-job->work);
        if(code)return code;
        if(!paper_bold(file,memory+job->bold,job->bold_bytes))return PAPER_FORMAT;
        int n=paper_count(file);reply->pages=n;
        for(int i=0;i<n;i++){
            int w,h;
            if(!paper_size(file,i,&w,&h))return PAPER_FORMAT;
            reply->sizes[i][0]=w;reply->sizes[i][1]=h;
        }
        return PAPER_OK;
    }
    if(!file||loan)return PAPER_FORMAT;
    return paper_render(file,job->page,job->angle,memory+job->font,job->font_bytes,
                        (u32*)(memory+job->image),job->width,job->height,&reply->page);
}
void pruva_main(void){
    const PaperJob *job=(const PaperJob*)(PVA_BASE+PVA_INPUT);
    PaperReply *reply=(PaperReply*)(PVA_BASE+PVA_OUTPUT);
    for(;;){
        reply->status=request(job,reply);
        pva_call(WORKER_RETURN,0);
    }
}
