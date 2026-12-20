/* Video broker. A stopped or preempted worker never publishes a partial
 * frame. The kernel selects the buffer and validates every file offset. */
#include "frames.h"
#include "gfx.h"
#include "worker.h"

void frames_close(Frames *f){
    task_stop(&f->task);
    memset(f,0,sizeof *f);
}
bool frames_open(Frames *f,const Avi *clip){
    frames_close(f);
    if(!clip||clip->status!=AVI_READY||!clip->frames||!clip->largest)return false;
    f->room=align_up(clip->largest,4096);
    u32 w=clip->width,h=clip->height;
    f->pixels=align_up(w*h*4,4096);
    f->work=f->room+2*f->pixels;
    u32 scratch=clip->codec==AVI_MJPEG?
        6*(w+31)*(h+31)+((w+31)/8+1)*6*68:0;
    f->capacity=align_up(f->work+scratch,4096);
    if(f->capacity>WORKER_LIMIT)return false;
    size_t n;
    const void *code=application_package(A_FRAME,&n);
    if(!code||!task_worker_start(&f->task,code,n))return false;
    f->arena=task_worker_memory(&f->task,f->capacity);
    if(!f->arena){frames_close(f);return false;}
    f->clip=clip;f->surface=-1;
    return true;
}
bool frames_begin(Frames *f,u32 index){
    if(!f->arena||f->active||!avi_frame(f->clip,index))return false;
    f->index=index;f->filled=0;f->decoding=false;f->active=true;
    return true;
}
int frames_step(Frames *f){
    if(!f->active||!f->arena)return AVI_BAD;
    const Avi *a=f->clip;
    if(!f->decoding){
        const AviPiece *piece=avi_frame(a,f->index);
        if(!piece||piece->len>f->room||piece->pos>a->bytes||piece->len>a->bytes-piece->pos||
           f->filled>=piece->len)return AVI_BAD;
        u32 n=min(4*FS_CHUNK,piece->len-f->filled);
        if(!a->read(a->context,piece->pos+f->filled,f->arena+f->filled,n))return AVI_IO;
        f->filled+=n;
        if(f->filled<piece->len)return AVI_MORE;
        FrameJob *job=(FrameJob*)(f->task.space+PVA_INPUT);
        *job=(FrameJob){a->width,a->height,a->codec,a->stride,a->top_down,piece->len,
              f->room+(f->surface==0?f->pixels:0),f->work,f->capacity};
        *(u32*)(f->task.space+PVA_OUTPUT)=0;
        f->decoding=true;
    }
    int result=task_worker_poll(&f->task,3);
    if(!result)return AVI_MORE;
    f->active=false;
    if(result<0||*(u32*)(f->task.space+PVA_OUTPUT)!=1)return AVI_BAD;
    f->surface=f->surface==0?1:0;
    if(f->task.frames==1)logf_("Movie: first frame CPL=%lu bytes=%u\n",f->task.regs.cs&3,f->filled);
    return AVI_READY;
}
const u32 *frames_pixels(const Frames *f){
    return f->arena&&f->surface>=0?(const u32*)(f->arena+f->room+f->pixels*f->surface):NULL;
}
