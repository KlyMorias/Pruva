/* Each untrusted still image gets a fresh CPL3 address space. Private
 * output is published only on completion, with kernel-owned bounds. */
#include "raster.h"
#include "frame_packet.h"
#include "gfx.h"
#include "jpeg.h"
#include "png.h"
#include "worker.h"

void raster_end(Raster *r){
    task_stop(&r->task);
    r->memory=NULL;
}
bool raster_begin(Raster *r,const void *file,u32 n,int width,int height){
    raster_end(r);
    bool jpg=jpeg_header(file,n);
    if((!jpg&&!png_header(file,n))||n>JPEG_BYTES||width<=0||height<=0||
       width>1920||height>1080)return false;
    size_t size;
    const void *code=application_package(A_FRAME,&size);
    if(!code||!task_worker_start(&r->task,code,size))return false;
    u32 offset=align_up(n,4096),work=offset+align_up(width*height*4,4096);
    u32 capacity=work+(jpg?24*1024*1024:0);
    r->memory=task_worker_memory(&r->task,capacity);
    if(!r->memory&&jpg){
        capacity=work+6*1024*1024;
        r->memory=task_worker_memory(&r->task,capacity);
    }
    if(!r->memory){raster_end(r);return false;}
    r->offset=offset;r->max_width=width;r->max_height=height;
    memcpy(r->memory,file,n);
    FrameJob *job=(FrameJob*)(r->task.space+PVA_INPUT);
    *job=(FrameJob){.width=width,.height=height,.codec=FRAME_STILL,.length=n,
                   .image=offset,.scratch=work,.capacity=capacity};
    memset(r->task.space+PVA_OUTPUT,0,sizeof(FrameReply));
    return true;
}
int raster_poll(Raster *r,RasterImage *out){
    if(!r->memory)return -1;
    int result=task_worker_poll(&r->task,3);
    if(!result)return 0;
    FrameReply reply=*(FrameReply*)(r->task.space+PVA_OUTPUT);
    int status=-1;
    if(result>0&&reply.success==1&&reply.width&&reply.height&&
       reply.width<=r->max_width&&reply.height<=r->max_height){
        u32 bytes=reply.width*reply.height*4;
        u32 *image=page_acquire(bytes);
        if(image){
            memcpy(image,r->memory+r->offset,bytes);
            *out=(RasterImage){image,reply.width,reply.height};status=1;
            logf_("Raster: CPL=%lu %ux%u\n",r->task.regs.cs&3,reply.width,reply.height);
        }
    }
    raster_end(r);
    return status;
}
