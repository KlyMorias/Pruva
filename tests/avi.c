#include "avi.h"
#include "jpeg.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct { u8 *data;u32 len;int fail,reads; } Reader;
static bool load(void *ctx,u32 offset,void *out,u32 n){
    Reader *r=ctx;
    assert(n&&offset<=r->len&&n<=r->len-offset);
    if(++r->reads==r->fail)return false;
    memcpy(out,r->data+offset,n);
    return true;
}
static int index_all(Avi *a,Reader *r){
    r->reads=0;
    int s=avi_open(a,r->len,load,r),step=0;
    while(!s){
        u32 p=a->percent;
        s=avi_index(a,7);
        assert(++step<50000&&a->percent>=p&&a->percent<=100);
    }
    return s;
}
static void malformed(Reader *r,int calls){
    Avi a;
    for(int i=1;i<=calls;i++){
        r->fail=i;
        assert(index_all(&a,r)==AVI_IO);avi_close(&a);
    }
    r->fail=0;
    for(int i=0;i<1400;i++){
        u32 saved=r->len,offset=rand()%(i&1?(u32)min(saved,10000):saved);
        u8 change=1u<<(rand()%8);
        r->data[offset]^=change;
        if(i%7==0)r->len=offset;
        if(index_all(&a,r)==AVI_READY){
            assert(a.frames&&a.frames<=AVI_MAX_FRAMES);
            for(u32 j=0;j<a.frames;j++){
                const AviPiece *p=avi_frame(&a,j);
                assert(p->pos<r->len&&p->len<=r->len-p->pos);
            }
        }
        avi_close(&a);r->len=saved;r->data[offset]^=change;
    }
}
int main(int argc,char **argv){
    assert(argc==4);
    FILE *src=fopen(argv[1],"rb");assert(src);
    assert(fseek(src,0,SEEK_END)==0);
    long n=ftell(src);assert(n>0&&n<=AVI_BYTES);
    Reader r={.data=malloc(n),.len=n};rewind(src);
    assert(fread(r.data,1,n,src)==(size_t)n);fclose(src);
    Avi a;
    int code=index_all(&a,&r);
    if(code!=AVI_READY)fprintf(stderr,"AVI error %d at %u track %d codec %u frames %u/%u\n",
        code,a.offset,a.video_track,a.codec,a.frames,a.claimed);
    assert(code==AVI_READY&&a.frames&&a.largest&&a.percent==100);
    int calls=r.reads;
    printf("%u %u %u %u %u %u %u %u %u\n",a.width,a.height,a.frames,a.milliseconds,
        a.fps_num,a.fps_den,a.audio.hz,a.audio.channels,a.audio.frames);
    FILE *raw=fopen(argv[2],"wb");assert(raw);
    u32 size=a.width*a.height*4,*pixels=malloc(size);assert(pixels);
    u8 *encoded=malloc(a.largest);assert(encoded);
    assert(!avi_frame(&a,a.frames));
    for(u32 i=0;i<a.frames;i++){
        const AviPiece *p=avi_frame(&a,i);
        assert(p&&p->len<=a.largest&&load(&r,p->pos,encoded,p->len));
        if(a.codec==AVI_MJPEG){
            JpegInfo info;
            assert(jpeg_decode(encoded,p->len,pixels,a.width,a.height,&info));
            assert((u32)info.width==a.width&&(u32)info.height==a.height);
        }else{
            assert(!avi_bitmap(&a,encoded,p->len,pixels,size-1));
            assert(avi_bitmap(&a,encoded,p->len,pixels,size));
        }
        assert(fwrite(pixels,1,size,raw)==size);
    }
    assert(!fclose(raw));
    FILE *pcm=fopen(argv[3],"wb");assert(pcm);
    int stride=a.audio.depth*a.audio.channels/8;
    u8 samples[4096*4];
    Wave part;
    for(u32 i=0;i<a.audio.frames;){
        u32 count=1+(rand()%4096);
        assert(avi_audio(&a,i,count,samples,&part)&&part.frames&&part.frames<=count);
        assert(fwrite(samples,stride,part.frames,pcm)==part.frames);
        i+=part.frames;
    }
    assert(!avi_audio(&a,0,4097,samples,&part));
    assert(!avi_audio(&a,a.audio.frames,1,samples,&part));
    assert(!fclose(pcm));
    free(encoded);free(pixels);avi_close(&a);
    malformed(&r,calls);
    free(r.data);return 0;
}
