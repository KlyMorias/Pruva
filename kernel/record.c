#include "record.h"

typedef struct PACK {
    char riff[4];u32 size;
    char wave[4],fmt[4];
    u32 n;u16 pcm,channels;
    u32 hz,rate;u16 align,depth;
    char data[4];u32 audio;
} WavHeader;
_Static_assert(sizeof(WavHeader)==RECORD_HEADER,"WAVE header size");

void record_init(Recording *r,bool stereo,int capacity){
    memset(r,0,sizeof *r);
    r->hz=stereo?48000:16000;
    r->channels=stereo?2:1;
    r->limit=min(min(capacity,RECORD_MAX),record_rate(r)*RECORD_SECONDS);
    r->limit=max(r->limit,0)/(2*r->channels)*(2*r->channels);
}
void record_reset(Recording *r){
    for(int i=0;i<RECORD_PARTS&&r->parts[i];i++)page_release(r->parts[i]);
    memset(r,0,sizeof *r);
}
void record_gap(Recording *r){
    memset(r->filter,0,sizeof r->filter);
    r->phase=0;r->level=0;
}
/* Symmetric, 63-tap Hamming-windowed sinc, 7 kHz cutoff at 48 kHz.
 * Sum of absolute Q15 coefficients is 57876, so all sums fit i32. */
static i16 filtered(const Recording *r){
    static const i16 tap[32]={
        -4,20,32,19,-17,-53,-54,0,80,118,56,-88,-207,-174,38,291,
        361,117,-320,-607,-428,211,878,966,173,-1126,-1946,-1253,1301,4983,8244,9546
    };
    int sum=tap[31]*r->filter[(r->write-32)&63];
    for(unsigned k=0;k<31;k++)
        sum+=tap[k]*(r->filter[(r->write-1-k)&63]+r->filter[(r->write-63+k)&63]);
    return clamp((sum+16384)>>15,-32768,32767);
}
bool record_pcm(Recording *r,const i16 *stereo,int frames){
    if(!r||!stereo||frames<0||!r->hz)return false;
    int level=0;
    for(int i=0;i<frames;i++){
        i16 left=*stereo++,right=*stereo++;
        if(r->channels==1){
            r->filter[r->write++&63]=(left+right)/2;
            if(++r->phase<3)continue;
            r->phase=0;left=right=filtered(r);
        }
        if(r->bytes>=r->limit)return false;
        int index=r->bytes/RECORD_PAGE;
        if(!r->parts[index]){
            r->parts[index]=page_acquire(RECORD_PAGE);
            if(!r->parts[index])return false;
        }
        i16 *dst=(i16*)(r->parts[index]+r->bytes%RECORD_PAGE);
        dst[0]=left;
        if(r->channels==2)dst[1]=right;
        r->bytes+=r->channels*2;
        int amplitude=max(abs_i(left),abs_i(right));
        level=max(level,amplitude);
        r->current=max(r->current,amplitude);
        if(r->bytes%(record_rate(r)/50)==0){
            r->graph[r->columns++%RECORD_PEAKS]=r->current;
            r->current=0;
        }
    }
    r->peak=max(r->peak,level);
    r->level=max(level,r->level*3/4);
    return r->bytes<r->limit;
}
bool record_read(void *source,u8 *dest,u32 n){
    RecordSource *s=source;
    if(!s||!dest||!s->rec)return false;
    const Recording *r=s->rec;
    if(!r->hz||s->offset<0||s->offset>r->bytes+RECORD_HEADER||
        n>(u32)(r->bytes+RECORD_HEADER-s->offset))return false;
    if(s->offset<RECORD_HEADER){
        WavHeader w={"RIFF",36+r->bytes,"WAVE","fmt ",16,1,r->channels,r->hz,
            record_rate(r),r->channels*2,16,"data",r->bytes};
        int size=min(RECORD_HEADER-s->offset,n);
        memcpy(dest,(u8*)&w+s->offset,size);
        dest+=size;n-=size;s->offset+=size;
    }
    while(n){
        int a=s->offset-RECORD_HEADER,b=a%RECORD_PAGE;
        int size=min(RECORD_PAGE-b,n);
        if(!r->parts[a/RECORD_PAGE])return false;
        memcpy(dest,r->parts[a/RECORD_PAGE]+b,size);
        dest+=size;n-=size;s->offset+=size;
    }
    return true;
}
