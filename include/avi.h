#pragma once
#include "wave.h"

/* Single RIFF segment with one seekable, independently coded video stream
 * and optional interleaved PCM. All offsets are relative to the owning file. */
enum {
    AVI_READY=1,AVI_MORE=0,AVI_BAD=-1,AVI_IO=-2,AVI_CODEC=-3,AVI_LIMIT=-4,AVI_MEMORY=-5,
    AVI_MJPEG=1,AVI_BGR24=2,AVI_BGR32=3,AVI_PAGES=128,AVI_PIECES=1024,
    AVI_MAX_FRAMES=AVI_PAGES*AVI_PIECES,AVI_BYTES=512*1024*1024,AVI_PIXELS=1920*1080
};
typedef bool (*AviRead)(void *context,u32 position,void *output,u32 bytes);
typedef struct {u32 pos,len,start;} AviPiece;
typedef struct {
    AviRead read;
    void *context;
    u32 bytes,width,height,fps_num,fps_den,codec,stride;
    u32 frames,claimed,largest,milliseconds;
    bool top_down,audio_skipped;
    Wave audio;
    /* Internal scanner state. The optional idx1 index is not trusted. */
    int video_track,sound_track,depth,tracks,status;
    u32 audio_pieces,visited,percent,offset,begin,end[5],next[5];
    AviPiece *video[AVI_PAGES],*pcm[AVI_PAGES];
} Avi;
static inline bool avi_header(const u8 *b,size_t n){
    return b&&n>=12&&!memcmp(b,"RIFF",4)&&!memcmp(b+8,"AVI ",4);
}
int avi_open(Avi *a,u32 bytes,AviRead read,void *ctx);
int avi_index(Avi *a,int steps);
void avi_close(Avi *a);
const AviPiece *avi_frame(const Avi *a,u32 index);
bool avi_audio(const Avi *a,u32 frame,u32 count,u8 *output,Wave *slice);
bool avi_bitmap(const Avi *a,const u8 *data,u32 bytes,void *out,u32 size);
