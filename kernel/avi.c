/* Streaming RIFF/AVI reader. Build an index from verified chunks instead
 * of following arbitrary offsets from a file's optional index. A bounded
 * scan step can be interleaved with input, rendering and audio. */
#include "avi.h"
#include "jpeg.h"

typedef struct {u8 type[4];u32 begin,end,next;} Chunk;
static u16 u16le(const u8 *p){return (u16)p[0]|((u16)p[1]<<8);}
static u32 u32le(const u8 *p){return u16le(p)|((u32)u16le(p+2)<<16);}
static bool tag(const u8 *a,const char *b){return !memcmp(a,b,4);}
static bool read_(Avi *a,u32 pos,void *output,u32 n){
    if(pos>a->bytes||n>a->bytes-pos)return false;
    if(a->read(a->context,pos,output,n))return true;
    a->status=AVI_IO;return false;
}
static bool chunk(Avi *a,u32 pos,u32 end,Chunk *c){
    u8 h[8];
    if(pos>end||end-pos<8||!read_(a,pos,h,sizeof h))return false;
    u32 n=u32le(h+4);
    if(n>end-pos-8)return false;
    c->begin=pos+8;c->end=c->begin+n;c->next=c->end+(n&1);
    memcpy(c->type,h,4);
    return c->next<=end;
}
static bool list(Avi *a,const Chunk *c,u8 kind[4]){
    return c->end-c->begin>=4&&read_(a,c->begin,kind,4);
}
static bool bad(Avi *a,int status){a->status=status;return false;}
static bool video(Avi *a,const u8 *h,const u8 *f,u32 n){
    if(a->video_track>=0)return bad(a,AVI_CODEC);
    if(n<40||u32le(f)<40||u32le(f)>n||u16le(f+12)!=1)return false;
    u32 w=u32le(f+4),height=u32le(f+8);
    a->top_down=!!(height>>31);
    u32 abs_h=a->top_down?0u-height:height;
    if(!w||w>4096||!abs_h||abs_h>4096||w*abs_h>AVI_PIXELS)return bad(a,AVI_LIMIT);
    if(u32le(h+28))return bad(a,AVI_CODEC); /* delayed start */
    a->width=w;a->height=abs_h;
    a->fps_den=u32le(h+20);a->fps_num=u32le(h+24);a->claimed=u32le(h+32);
    if(!a->fps_den||a->fps_den>1000000||a->fps_num<a->fps_den||
       a->fps_num>120*a->fps_den||a->claimed>AVI_MAX_FRAMES)return bad(a,AVI_LIMIT);
    int bpp=u16le(f+14);
    if(tag(f+16,"MJPG")||tag(f+16,"mjpg")||tag(f+16,"JPEG")||tag(f+16,"jpeg")){
        a->codec=AVI_MJPEG;
    }else if(!u32le(f+16)&&(bpp==24||bpp==32)){
        a->codec=bpp==24?AVI_BGR24:AVI_BGR32;
        a->stride=(w*(bpp/8)+3)&~3u;
    }else return bad(a,AVI_CODEC);
    a->video_track=a->tracks;
    return true;
}
static bool audio(Avi *a,const u8 *h,const u8 *f,u32 n){
    if(n<16)return false;
    if(a->sound_track>=0)return true;
    u32 hz=u32le(f+4),number=u16le(f+2),bits=u16le(f+14);
    if(u16le(f)!=1||hz<8000||hz>96000||!number||number>2||
       (bits!=8&&bits!=16)||u32le(h+28)){
        a->audio_skipped=true;
        return true;
    }
    u32 stride=number*bits/8;
    if(u16le(f+12)!=stride||u32le(f+8)!=hz*stride)return false;
    a->audio=(Wave){.hz=hz,.channels=number,.depth=bits};
    a->audio_skipped=false;
    a->sound_track=a->tracks;
    return true;
}
static bool stream(Avi *a,u32 pos,u32 end){
    u8 h[56],f[40]={0};
    bool header=false;
    u32 length=0;
    for(int count=0;pos<end;count++){
        Chunk c;
        if(count>=256||!chunk(a,pos,end,&c))return false;
        u32 n=c.end-c.begin;
        if(tag(c.type,"strh")){
            if(header||n<sizeof h||!read_(a,c.begin,h,sizeof h))return false;
            header=true;
        }else if(tag(c.type,"strf")){
            if(length||!n||!read_(a,c.begin,f,min(n,sizeof f)))return false;
            length=n;
        }
        pos=c.next;
    }
    if(!header)return false;
    if(tag(h,"vids"))return video(a,h,f,length);
    if(tag(h,"auds"))return audio(a,h,f,length);
    return true;
}
static bool headers(Avi *a,u32 pos,u32 end){
    u8 h[56];bool found=false;
    for(int count=0;pos<end;count++){
        Chunk c;
        if(count>=256||!chunk(a,pos,end,&c))return false;
        if(tag(c.type,"avih")){
            if(found||c.end-c.begin<sizeof h||!read_(a,c.begin,h,sizeof h))return false;
            found=true;
        }else if(tag(c.type,"LIST")){
            u8 t[4];if(!list(a,&c,t))return false;
            if(tag(t,"strl")){
                if(a->tracks>=16||!stream(a,c.begin+4,c.end))return false;
                a->tracks++;
            }
        }
        pos=c.next;
    }
    if(!found||a->video_track<0||u32le(h+24)!=(u32)a->tracks||
       u32le(h+32)!=a->width||u32le(h+36)!=a->height)return false;
    if(a->claimed&&u32le(h+16)&&a->claimed!=u32le(h+16))return false;
    if(!a->claimed)a->claimed=u32le(h+16);
    return a->claimed<=AVI_MAX_FRAMES;
}
int avi_open(Avi *a,u32 bytes,AviRead read,void *ctx){
    if(!a)return AVI_BAD;
    memset(a,0,sizeof *a);
    a->status=AVI_BAD;a->video_track=a->sound_track=-1;
    a->read=read;a->context=ctx;a->bytes=bytes;
    if(!read||bytes<12||bytes>AVI_BYTES)return a->status;
    u8 h[12];
    if(!read_(a,0,h,12)||!avi_header(h,12)||u32le(h+4)!=bytes-8)return a->status;
    u32 pos=12;
    bool found=false;
    for(int count=0;pos<bytes;count++){
        Chunk c;
        if(count>=2048||!chunk(a,pos,bytes,&c))return a->status;
        if(tag(c.type,"LIST")){
            u8 t[4];if(!list(a,&c,t))return a->status;
            if(tag(t,"hdrl")){
                if(found||!headers(a,c.begin+4,c.end))return a->status;
                found=true;
            }else if(tag(t,"movi")){
                if(!found||a->begin)return a->status;
                a->offset=a->begin=c.begin+4;
                a->end[0]=c.end;
            }
        }
        pos=c.next;
    }
    if(!found||!a->begin||a->end[0]<=a->begin)return a->status;
    return a->status=AVI_MORE;
}
static const AviPiece *block(AviPiece *const *list,u32 i){
    return &list[i/AVI_PIECES][i%AVI_PIECES];
}
static bool add(Avi *a,AviPiece **p,u32 *n,AviPiece item){
    if(*n>=AVI_MAX_FRAMES)return bad(a,AVI_LIMIT);
    u32 page=*n/AVI_PIECES;
    if(!p[page]){
        p[page]=page_acquire(AVI_PIECES*sizeof(AviPiece));
        if(!p[page])return bad(a,AVI_MEMORY);
    }
    p[page][*n%AVI_PIECES]=item;
    (*n)++;
    return true;
}
static bool record(Avi *a,Chunk c){
    if(tag(c.type,"LIST")){
        u8 t[4];
        if(!list(a,&c,t))return false;
        if(tag(t,"rec ")){
            if(a->depth==4)return bad(a,AVI_LIMIT);
            a->depth++;a->next[a->depth]=c.next;
            a->end[a->depth]=c.end;a->offset=c.begin+4;
        }
        return true;
    }
    u8 *t=c.type;
    if(t[0]<'0'||t[0]>'9'||t[1]<'0'||t[1]>'9')return true;
    int stream=(t[0]-'0')*10+t[1]-'0';
    u32 n=c.end-c.begin;
    if(stream==a->video_track&&t[2]=='d'&&(t[3]=='c'||t[3]=='b')){
        if(!n){
            if(!a->frames)return false;
            return add(a,a->video,&a->frames,*block(a->video,a->frames-1));
        }
        if(a->codec==AVI_MJPEG){
            if(n<4||n>JPEG_BYTES)return false;
        }else if(n!=a->stride*a->height)return false;
        if(n>a->largest)a->largest=n;
        return add(a,a->video,&a->frames,(AviPiece){c.begin,n,0});
    }
    if(stream==a->sound_track&&t[2]=='w'&&t[3]=='b'&&n){
        int stride=a->audio.channels*a->audio.depth/8;
        if(!stride||n%stride)return false;
        AviPiece item={c.begin,n,a->audio.frames};
        if(!add(a,a->pcm,&a->audio_pieces,item))return false;
        a->audio.frames+=n/stride;
    }
    return true;
}
int avi_index(Avi *a,int steps){
    if(!a)return AVI_BAD;
    if(a->status!=AVI_MORE)return a->status;
    int limit=clamp(steps,1,1024);
    while(limit--){
        if(a->offset==a->end[a->depth]){
            if(a->depth){a->offset=a->next[a->depth--];continue;}
            if(!a->frames||(a->claimed&&a->frames!=a->claimed))return a->status=AVI_BAD;
            a->milliseconds=((u64)a->frames*1000*a->fps_den+a->fps_num-1)/a->fps_num;
            a->percent=100;
            return a->status=AVI_READY;
        }
        if(++a->visited>3u*AVI_MAX_FRAMES)return a->status=AVI_LIMIT;
        Chunk c;
        if(!chunk(a,a->offset,a->end[a->depth],&c))
            return a->status=a->status<0?a->status:AVI_BAD;
        a->offset=c.next;
        if(!record(a,c))return a->status=a->status<0?a->status:AVI_BAD;
    }
    a->percent=(u64)(a->offset-a->begin)*99/(a->end[0]-a->begin);
    return AVI_MORE;
}
const AviPiece *avi_frame(const Avi *a,u32 i){
    return a&&a->status==AVI_READY&&i<a->frames?block(a->video,i):NULL;
}
bool avi_audio(const Avi *a,u32 frame,u32 count,u8 *out,Wave *slice){
    if(!a||a->status!=AVI_READY||!count||!out||!slice||frame>=a->audio.frames||count>4096)return false;
    u32 stride=a->audio.channels*(a->audio.depth/8);
    count=min(count,a->audio.frames-frame);
    *slice=a->audio;slice->frames=count;
    u32 left=0,right=a->audio_pieces;
    while(left+1<right){
        u32 mid=(left+right)/2;
        if(block(a->pcm,mid)->start<=frame)left=mid;else right=mid;
    }
    while(count){
        if(left>=a->audio_pieces)return false;
        const AviPiece *p=block(a->pcm,left++);
        u32 skip=frame-p->start,frames=p->len/stride;
        if(skip>=frames)return false;
        u32 n=min(count,frames-skip);
        if(!a->read(a->context,p->pos+skip*stride,out,n*stride))return false;
        frame+=n;out+=n*stride;count-=n;
    }
    return true;
}
bool avi_bitmap(const Avi *a,const u8 *data,u32 n,void *out,u32 capacity){
    if(!a||a->status!=AVI_READY||!out||!data||(a->codec!=AVI_BGR24&&a->codec!=AVI_BGR32)||
       capacity<a->width*a->height*4||n!=a->stride*a->height)return false;
    u32 *pixels=out;
    for(u32 y=0;y<a->height;y++){
        const u8 *p=data+(a->top_down?y:a->height-y-1)*a->stride;
        for(u32 x=0;x<a->width;x++){
            *pixels++=p[0]|((u32)p[1]<<8)|((u32)p[2]<<16);
            p+=a->codec==AVI_BGR24?3:4;
        }
    }
    return true;
}
void avi_close(Avi *a){
    if(!a)return;
    for(int i=0;i<AVI_PAGES;i++){
        if(a->video[i])page_release(a->video[i]);
        if(a->pcm[i])page_release(a->pcm[i]);
    }
    memset(a,0,sizeof *a);a->status=AVI_BAD;
}
