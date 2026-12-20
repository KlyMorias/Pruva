/* Audio codec worker. This PVA does not receive keyboard state, device
 * addresses or file paths. File reads are serviced by the host only for the
 * selected track. All dynamic storage is local to this process. */
#include "codec.h"
#include <string.h>

#ifndef CODEC_HOSTED
void *memcpy(void *d,const void *s,size_t n){
    void *dst=d;
    __asm__ volatile("rep movsb":"+D"(d),"+S"(s),"+c"(n)::"memory");
    return dst;
}
void *memmove(void *d,const void *s,size_t n){
    if((uintptr_t)d<=(uintptr_t)s)return memcpy(d,s,n);
    while(n){n--;((unsigned char*)d)[n]=((const unsigned char*)s)[n];}
    return d;
}
int memcmp(const void *a,const void *b,size_t n){
    const unsigned char *x=a,*y=b;
    for(size_t i=0;i<n;i++)if(x[i]!=y[i])return x[i]-y[i];
    return 0;
}
void *memset(void *d,int c,size_t n){
    void *dst=d;
    __asm__ volatile("rep stosb":"+D"(d),"+c"(n):"a"(c):"memory");
    return dst;
}
static CodecPacket *const packet=(CodecPacket*)(PVA_BASE+PVA_OUTPUT);
static void exchange(void){pva_call(CODEC_SERVICE,0);}
#else
extern CodecPacket *packet;
void exchange(void);
#endif

typedef uint8_t byte;
typedef uint32_t uint;
static size_t low;
static void *allocate(size_t bytes){
    size_t at=(low+63)&~(size_t)63;
    if(at>=sizeof packet->arena||bytes>sizeof packet->arena-at)return NULL;
    low=at+bytes;
    return packet->arena+at;
}
/* The decoder is opened once per job. Its workspace is released together
 * with the address space. Whole-file helpers are never called. */
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#define DR_FLAC_NO_OGG
#define DR_FLAC_NO_SIMD
#define DRFLAC_MALLOC(n) allocate(n)
#define DRFLAC_REALLOC(p,n) ((p)?NULL:allocate(n))
#define DRFLAC_FREE(p) ((void)(p))
#define DRFLAC_ASSERT(e) do{if(!(e))__builtin_trap();}while(0)
#include "dr_flac/dr_flac.h"
#define MINIMP3_ONLY_MP3
#define MINIMP3_IMPLEMENTATION
#include "minimp3/minimp3.h"

static uint size,base,used,format,rate,channels,frames;
static uint sample_start,sample_count;
static uint smaller(uint a,uint b){return a<b?a:b;}
static bool read_at(uint at,void *buffer,uint count){
    if(at>size||count>size-at)return false;
    byte *p=buffer;
    while(count){
        if(at<base||at-base>=used){
            base=at&~(CODEC_BLOCK-1u);
            packet->status=CODEC_NEED;packet->offset=base;
            exchange();
            used=packet->received;
            if(used!=smaller(CODEC_BLOCK,size-base))return false;
        }
        uint n=smaller(used-(at-base),count);
        if(!n)return false;
        memcpy(p,packet->input+(at-base),n);
        count-=n;p+=n;at+=n;
    }
    return true;
}
static drflac *flac;
static uint file_pos;
static size_t flac_read(void *ctx,void *data,size_t count){
    (void)ctx;
    if(count>size-file_pos)count=size-file_pos;
    if(!read_at(file_pos,data,count))return 0;
    file_pos+=count;return count;
}
static drflac_bool32 flac_seek(void *ctx,int offset,drflac_seek_origin origin){
    (void)ctx;
    int64_t next=(int64_t)offset+(origin==drflac_seek_origin_start?0:file_pos);
    if(next<0||next>size)return DRFLAC_FALSE;
    file_pos=(uint)next;return DRFLAC_TRUE;
}
static bool parameters(void){
    return rate>=8000&&rate<=96000&&(channels==1||channels==2)&&frames&&frames<=0x7fffffffu;
}
static bool open_flac(void){
    file_pos=0;
    flac=drflac_open(flac_read,flac_seek,NULL,NULL);
    if(!flac||flac->bitsPerSample>24||flac->totalPCMFrameCount>0x7fffffff)return false;
    frames=flac->totalPCMFrameCount;rate=flac->sampleRate;channels=flac->channels;
    return parameters();
}

enum { STRIDE=128, MARKS=32768, MAX_MP3=1600 };
typedef struct {uint size,hz,samples,channels;} Header;
static struct {
    mp3dec_t decoder;
    uint mark[MARKS],blocks,samples,offset,first,trim,stream_start;
    uint next,available,index;
    int16_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
} mp;

static uint big32(const byte *p){return (uint)p[0]<<24|(uint)p[1]<<16|(uint)p[2]<<8|p[3];}
static bool header(uint at,Header *out){
    byte b[4];
    if(!read_at(at,b,4)||b[0]!=255||(b[1]&0xe6)!=0xe2)return false;
    int ver=(b[1]>>3)&3,hz=(b[2]>>2)&3,br=b[2]>>4;
    if(ver==1||hz==3||!br||br==15)return false;
    static const uint kbps[2][15]={{0,8,16,24,32,40,48,56,64,80,96,112,128,144,160},
                                   {0,32,40,48,56,64,80,96,112,128,160,192,224,256,320}};
    static const uint rates[3]={44100,48000,32000};
    out->hz=rates[hz]>>(ver==3?0:ver==2?1:2);
    out->channels=(b[3]>>6)==3?1:2;
    out->samples=ver==3?1152:576;
    out->size=(ver==3?144000u:72000u)*kbps[ver==3][br]/out->hz+((b[2]>>1)&1);
    return out->size<=size-at&&out->size<=MAX_MP3&&out->size>=24;
}
static bool open_mp3(void){
    byte b[10];uint start=0;
    memset(&mp,0,sizeof mp);
    if(!read_at(0,b,sizeof b))return false;
    if(!memcmp(b,"ID3",3)){
        if(b[3]<2||b[3]>4||((b[6]|b[7]|b[8]|b[9])&128))return false;
        start=10u+((uint)b[6]<<21)+((uint)b[7]<<14)+((uint)b[8]<<7)+b[9];
        if(b[3]==4&&(b[5]&16))start+=10;
    }
    Header h;
    if(!header(start,&h))return false;
    rate=h.hz;channels=h.channels;mp.samples=h.samples;
    byte frame[MAX_MP3];
    if(!read_at(start,frame,h.size))return false;
    uint x=4+(h.samples==1152?(channels==1?17:32):(channels==1?9:17));
    if(x+8<=h.size&&(!memcmp(frame+x,"Xing",4)||!memcmp(frame+x,"Info",4))){
        uint flags=big32(frame+x+4);
        x+=8+((flags&1)?4:0)+((flags&2)?4:0)+((flags&4)?100:0)+((flags&8)?4:0);
        if(x+24<=h.size&&(!memcmp(frame+x,"LAME",4)||!memcmp(frame+x,"Lavc",4)||!memcmp(frame+x,"Lavf",4))){
            uint lead=(uint)frame[x+21]<<4|(frame[x+22]>>4);
            uint trail=((uint)frame[x+22]&15)<<8|frame[x+23];
            if(lead||trail){mp.first=lead+529;mp.trim=trail>529?trail-529:0;}
        }
        start+=h.size;
    }
    mp.stream_start=mp.offset=start;
    return true;
}
static bool same(const Header *h){
    return h->hz==rate&&h->channels==channels&&h->samples==mp.samples;
}
/* Index a bounded range per request. Short reads and appended invalid
 * frames are rejected, apart from standard trailing metadata and padding. */
static int scan_mp3(void){
    uint end=mp.offset+CODEC_BLOCK*2;
    while(mp.offset<size){
        if(mp.offset>=end){
            packet->progress=(uint)((uint64_t)mp.offset*100/size);
            return CODEC_MORE;
        }
        Header h;
        if(!header(mp.offset,&h)||!same(&h)){
            byte b[8];uint n=smaller(sizeof b,size-mp.offset);
            if(!read_at(mp.offset,b,n))return CODEC_ERROR;
            if(n>=3&&!memcmp(b,"TAG",3)&&size-mp.offset==128)break;
            if(n>=8&&!memcmp(b,"APETAGEX",8))break;
            if(size-mp.offset<=4096){
                byte rest[4096];n=size-mp.offset;
                if(!read_at(mp.offset,rest,n))return CODEC_ERROR;
                for(uint i=0;i<n;i++)if(rest[i])return CODEC_ERROR;
                break;
            }
            return CODEC_ERROR;
        }
        if(mp.blocks>=0x7fffffffu/mp.samples||mp.blocks/STRIDE>=MARKS)return CODEC_ERROR;
        if(!(mp.blocks%STRIDE))mp.mark[mp.blocks/STRIDE]=mp.offset;
        mp.blocks++;mp.offset+=h.size;
    }
    uint raw=mp.samples*mp.blocks;
    if(raw<=mp.first+mp.trim||mp.blocks<2)return CODEC_ERROR;
    frames=raw-mp.first-mp.trim;
    mp.next=mp.stream_start;
    mp3dec_init(&mp.decoder);
    return parameters()?CODEC_OK:CODEC_ERROR;
}
static bool decode(bool warmup){
    Header h;
    if(!header(mp.next,&h)||!same(&h))return false;
    byte input[MAX_MP3];
    if(!read_at(mp.next,input,h.size))return false;
    mp3dec_frame_info_t info={0};
    int count=mp3dec_decode_frame(&mp.decoder,input,h.size,mp.pcm,&info);
    if(info.frame_bytes!=(int)h.size||info.frame_offset||info.layer!=3||
       info.hz!=(int)rate||info.channels!=(int)channels)return false;
    mp.next+=h.size;
    if(warmup)return true;
    if(count!=(int)mp.samples)return false;
    mp.index=0;mp.available=count;
    return true;
}
static bool seek_mp3(uint frame){
    uint sample=frame+mp.first;
    uint target=sample/mp.samples,first=target>12?target-12:0;
    if(target>=mp.blocks)return false;
    uint n=first/STRIDE;
    mp.next=mp.mark[n];
    for(uint i=n*STRIDE;i<first;i++){
        Header h;
        if(!header(mp.next,&h)||!same(&h))return false;
        mp.next+=h.size;
    }
    memset(&mp.decoder,0,sizeof mp.decoder);mp3dec_init(&mp.decoder);
    for(uint i=first;i<target;i++)if(!decode(true))return false;
    if(!decode(false))return false;
    mp.index=sample%mp.samples;mp.available-=mp.index;
    return true;
}
static bool read_mp3(int16_t *dst,uint count){
    while(count){
        if(!mp.available&&!decode(false))return false;
        uint n=smaller(count,mp.available);
        memcpy(dst,mp.pcm+mp.index*channels,n*channels*2);
        dst+=n*channels;mp.index+=n;mp.available-=n;count-=n;
    }
    return true;
}
static bool samples(uint frame){
    if(frame>=frames)return false;
    uint count=smaller(CODEC_SAMPLES,frames-frame);
    uint keep=0;
    if(sample_count&&frame>=sample_start&&frame<=sample_start+sample_count){
        keep=sample_start+sample_count-frame;
        memmove(packet->samples,packet->samples+(frame-sample_start)*channels,keep*channels*2);
    }else if(format==CODEC_FLAC){
        if(!drflac_seek_to_pcm_frame(flac,frame))return false;
    }else if(!seek_mp3(frame))return false;
    uint need=count-keep;
    int16_t *dst=packet->samples+keep*channels;
    if(need){
        if(format==CODEC_FLAC){
            if(drflac_read_pcm_frames_s16(flac,need,dst)!=need)return false;
        }else if(!read_mp3(dst,need))return false;
    }
    sample_start=frame;sample_count=count;packet->count=count;
    return true;
}
void codec_request(void){
    int result=CODEC_ERROR;
    if(packet->command==CODEC_OPEN){
        size=packet->bytes;format=packet->format;
        low=base=used=sample_start=sample_count=frames=0;
        flac=NULL;
        if(size&&size<=(512u<<20)){
            if(format==CODEC_MP3&&open_mp3())result=scan_mp3();
            else if(format==CODEC_FLAC&&open_flac())result=CODEC_OK;
        }
    }else if(packet->command==CODEC_SCAN&&format==CODEC_MP3&&!frames&&mp.samples)result=scan_mp3();
    else if(packet->command==CODEC_READ&&frames&&parameters()&&samples(packet->target))result=CODEC_OK;
    if(result==CODEC_OK){
        packet->rate=rate;packet->channels=channels;packet->frames=frames;
    }
    packet->status=result;
}
#ifndef CODEC_HOSTED
void pruva_main(void){
    for(;;){codec_request();exchange();}
}
#endif
