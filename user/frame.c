/* Dedicated CPL3 worker. It can see exactly one compressed video packet,
 * its own output and scratch pages. Neither filesystem nor network calls
 * are available to it. It never chooses a pointer for the compositor. */
#include "pruva.h"
#include "worker.h"
#include "frame_packet.h"
#include "avi.h"
#include "jpeg.h"
#include "png.h"

static u8 *memory=(u8*)WORKER_BASE;
static u8 *scratch;
static u32 available;
static bool busy;
void *page_acquire(size_t n){
    if(!n||n>available||busy)return NULL;
    busy=true;
    return memset(scratch,0,n);
}
bool page_release(void *ptr){
    if(!busy||ptr!=scratch)return false;
    busy=false;return true;
}
static bool still(const FrameJob *job,u32 *image,FrameReply *reply){
    bool jpg=jpeg_header(memory,job->length);
    scratch=memory+job->scratch;
    available=job->capacity-job->scratch;
    busy=false;
    int w=0,h=0;
    if(jpg){
        JpegInfo info;
        if(!jpeg_size(memory,job->length,&info))return false;
        w=info.width;h=info.height;
    }else if(!png_size(memory,job->length,&w,&h))return false;
    if(w<=0||h<=0)return false;
    if(w>(int)job->width){h=max(1,(int)(job->width*h/w));w=job->width;}
    if(h>(int)job->height){w=max(1,(int)(job->height*w/h));h=job->height;}
    if(jpg?!jpeg_scaled(memory,job->length,image,w,h):!png_scaled(memory,job->length,image,w,h))return false;
    reply->width=w;reply->height=h;
    return true;
}
static bool decode(const FrameJob *job,FrameReply *reply){
    u32 w=job->width,h=job->height;
    if(!w||!h||w>4096||h>4096||w*h>AVI_PIXELS||job->capacity>WORKER_LIMIT||
       job->scratch>job->capacity||job->image>job->scratch||job->length>job->image||
       job->scratch-job->image<w*h*4)return false;
    u32 *image=(u32*)(memory+job->image);
    if(job->codec==FRAME_STILL)return still(job,image,reply);
    if(job->codec==AVI_MJPEG){
        JpegInfo info;
        scratch=memory+job->scratch;
        available=job->capacity-job->scratch;busy=false;
        if(!jpeg_size(memory,job->length,&info)||info.orientation!=1||
           (u32)info.width!=w||(u32)info.height!=h)return false;
        return jpeg_scaled(memory,job->length,image,w,h);
    }
    Avi clip={.codec=job->codec,.width=w,.height=h,.stride=job->stride,
              .top_down=job->top_down!=0,.status=AVI_READY};
    if(clip.stride!=((w*(job->codec==AVI_BGR24?3u:4u)+3)&~3u))return false;
    return avi_bitmap(&clip,memory,job->length,image,w*h*4);
}
void pruva_main(void){
    for(;;){
        const FrameJob *job=(const FrameJob*)(PVA_BASE+PVA_INPUT);
        FrameReply reply={0};
        reply.success=decode(job,&reply)?1:0;
        *(volatile FrameReply*)(PVA_BASE+PVA_OUTPUT)=reply;
        pva_call(WORKER_RETURN,0);
    }
}
