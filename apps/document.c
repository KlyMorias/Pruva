#include "document.h"
#include "gfx.h"
#include "worker.h"
_Static_assert(sizeof(PaperReply)<=sizeof(PvaSurface),"reply must fit the worker output");
_Static_assert(sizeof(PaperJob)<=4096,"request is one read-only page");
bool document_item(int id){
    if(!id)return true;
    const Node *n=node(id);
    return n&&n->type==NODE_PDF&&!fs_child(FS_TRASH,id);
}
void document_close(Document *d){
    task_stop(&d->task);memset(d,0,sizeof *d);
}
static bool readable(Document *d){
    return !d->id||(document_item(d->id)&&d->revision==file_revision[d->id]);
}
static PaperReply *reply(Document *d){return (PaperReply*)(d->task.space+PVA_OUTPUT);}
static void dispatch(Document *d){
    *(PaperJob*)(d->task.space+PVA_INPUT)=d->job;
    reply(d)->status=DOCUMENT_TASK;
    d->picture=NULL;d->page=NULL;d->step=DOCUMENT_BUSY;
}
int document_open(Document *d,int id){
    document_close(d);
    if(!document_item(id))return DOCUMENT_CHANGE;
    size_t n,normal,bold,code_len;
    const void *code=application_package(A_PAPER,&code_len);
    const u8 *manual=user_manual(&n);
    const u8 *regular=font_binary(F_DEJAVU,&normal);
    const u8 *heavy=font_binary(F_HEAVY,&bold);
    if(id)n=node(id)->len;
    if(!n||n>PAPER_BYTES||!regular||!heavy)return PAPER_LIMIT;
    if(!code||!task_worker_start(&d->task,code,code_len))return PAPER_MEMORY;
    d->id=id;d->revision=file_revision[id];
    PaperJob *j=&d->job;
    j->bytes=n;j->font=align_up(n,16);j->font_bytes=normal;
    j->bold=align_up(j->font+normal,16);j->bold_bytes=bold;
    j->image=align_up(j->bold+bold,4096);j->work=j->image+PAPER_PIXELS*4;
    /* Prefer a larger arena for image-heavy PDFs. In low memory a simple
     * document can be processed with as little as 6 MiB of scratch. */
    for(int mb=36;mb>=6;mb-=6){
        j->capacity=min(WORKER_LIMIT,j->work+(mb<<20));
        d->memory=task_worker_memory(&d->task,j->capacity);
        if(d->memory)break;
    }
    if(!d->memory){document_close(d);return PAPER_MEMORY;}
    memcpy(d->memory+j->font,regular,normal);memcpy(d->memory+j->bold,heavy,bold);
    if(id)d->step=DOCUMENT_READ;
    else{memcpy(d->memory,manual,n);d->copied=n;dispatch(d);}
    logf_("Paper: opened id=%d bytes=%u arena=%u\n",id,j->bytes,j->capacity);
    return d->step;
}
int document_page(Document *d,int page,int w,int h,int angle){
    if(!d->memory||d->step==DOCUMENT_BUSY||d->step==DOCUMENT_READ)return DOCUMENT_TASK;
    if(!readable(d))return DOCUMENT_CHANGE;
    if(page<0||page>=d->pages||w<1||h<1||w>PAPER_MAX_SIDE||h>PAPER_MAX_SIDE||
       w*h>PAPER_PIXELS||angle<0||angle>=360||angle%90)return PAPER_LIMIT;
    PaperJob *j=&d->job;
    j->page=page;j->width=w;j->height=h;j->angle=angle;j->render=1;
    dispatch(d);
    return d->step;
}
static int accept(Document *d){
    const PaperReply *p=reply(d);
    const PaperJob *j=&d->job;
    if(p->status)return p->status<0?p->status:DOCUMENT_TASK;
    if(!j->render){
        if(!p->pages||p->pages>PAPER_PAGES)return DOCUMENT_TASK;
        d->pages=p->pages;
        for(int i=0;i<d->pages;i++)for(int k=0;k<2;k++){
            u32 len=p->sizes[i][k];
            if(len<1||len>40000)return DOCUMENT_TASK;
            d->size[i][k]=len;
        }
        logf_("Paper: pages=%d CPL=%lu\n",d->pages,d->task.regs.cs&3);
        return DOCUMENT_INDEX;
    }
    const PaperPage *page=&p->page;
    if(page->width!=j->width||page->height!=j->height||page->count>PAPER_LETTERS||
       page->page!=j->page||page->pages!=(u32)d->pages)return DOCUMENT_TASK;
    for(u32 i=0;i<page->count;i++){
        const PaperLetter *l=page->text+i;
        if(!l->code||l->code>0x10ffff||(l->code>=0xd800&&l->code<=0xdfff)||
           !l->w||!l->h||(u32)l->x+l->w>j->width||(u32)l->y+l->h>j->height)return DOCUMENT_TASK;
    }
    d->picture=(u32*)(d->memory+j->image);d->page=page;
    logf_("Paper: page=%u width=%u height=%u angle=%u text=%u omitted=%u\n",
          j->page+1,j->width,j->height,j->angle,page->count,page->omitted);
    return DOCUMENT_PAGE;
}
int document_poll(Document *d){
    if(!readable(d))return DOCUMENT_CHANGE;
    if(d->step==DOCUMENT_READ){
        u32 size=min(4*FS_CHUNK,d->job.bytes-d->copied);
        if(!fs_read_at(d->id,d->copied,d->memory+d->copied,size))return DOCUMENT_CHANGE;
        d->copied+=size;
        if(d->copied==d->job.bytes)dispatch(d);
        return d->step;
    }
    if(d->step==DOCUMENT_BUSY){
        int result=task_worker_poll(&d->task,4);
        if(result<0)return DOCUMENT_TASK;
        if(result==1)d->step=accept(d);
    }
    return d->step;
}
