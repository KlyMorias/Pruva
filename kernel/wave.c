/* RIFF WAVE, uncompressed little-endian integer PCM. The parser accepts
 * harmless ancillary chunks and skips their optional pad bytes. */
#include "wave.h"
static u16 get16(const u8 *s){return (u16)s[0]|((u16)s[1]<<8);}
static u32 get32(const u8 *s){return (u32)get16(s)|((u32)get16(s+2)<<16);}
bool wave_header(const u8 *p,size_t available,size_t bytes,Wave *result){
    if(!p||available<44||available>bytes||bytes>512u*1024*1024||memcmp(p,"RIFF",4)||memcmp(p+8,"WAVE",4)||get32(p+4)!=bytes-8)return false;
    Wave a={0};
    u32 width=0;
    for(size_t pos=12;pos<bytes;){
        if(pos>available||available-pos<8)return false;
        const u8 *s=p+pos;
        u32 n=get32(s+4);
        pos+=8;
        if(n>bytes-pos)return false;
        const u8 *chunk=p+pos;
        if(!memcmp(s,"fmt ",4)){
            if(width||n<16||available-pos<16||get16(chunk)!=1)return false;
            a.channels=get16(chunk+2);a.hz=get32(chunk+4);a.depth=get16(chunk+14);
            if((a.channels!=1&&a.channels!=2)||a.hz<8000||a.hz>96000||(a.depth!=8&&a.depth!=16))return false;
            width=a.channels*(a.depth/8);
            if(get16(chunk+12)!=width||get32(chunk+8)!=a.hz*width)return false;
        }else if(!memcmp(s,"data",4)){
            if(!width||a.data||!n||n%width)return false;
            a.data=pos;a.frames=n/width;
            if(available<bytes)break;
        }
        pos+=n;
        if((n&1)&&pos<bytes)pos++;
    }
    if(!a.frames)return false;
    if(result)*result=a;
    return true;
}
/* A compressed header is a hint for the player, never a decoder. The
 * complete compressed stream is handled in a separate address space. */
int audio_format(const u8 *p,u32 available,u32 bytes){
    if(!p||available<10||available>bytes||bytes>(512u<<20))return -1;
    if(!memcmp(p,"fLaC",4)){
        if(available<42||(p[4]&127)||p[5]||p[6]||p[7]!=34)return -1;
        u32 rate=(u32)p[18]<<12|(u32)p[19]<<4|(p[20]>>4);
        u32 channels=((p[20]>>1)&7)+1,bits=((p[20]&1)<<4)+(p[21]>>4)+1;
        return rate>=8000&&rate<=96000&&channels<=2&&bits<=24?MEDIA_FLAC:-1;
    }
    if(!memcmp(p,"ID3",3)){
        if(p[3]<2||p[3]>4||((p[6]|p[7]|p[8]|p[9])&128))return -1;
        u32 start=10u+((u32)p[6]<<21)+((u32)p[7]<<14)+((u32)p[8]<<7)+p[9];
        if(p[3]==4&&(p[5]&16))start+=10;
        if(start+4>bytes)return -1;
        if(start+4>available)return MEDIA_MP3;
        p+=start;available-=start;bytes-=start;
    }
    if(p[0]==0xff&&(p[1]&0xe6)==0xe2&&((p[1]>>3)&3)!=1&&
       ((p[2]>>2)&3)!=3&&(p[2]>>4)>0&&(p[2]>>4)<15)return MEDIA_MP3;
    return wave_header(p,available,bytes,NULL)?MEDIA_WAV:-1;
}
bool wave_parse(const u8 *p,size_t bytes,Wave *result){
    return wave_header(p,bytes,bytes,result);
}
static inline int channel(const u8 *samples,const Wave *w,u32 index){
    return w->depth==16?(i16)get16(samples+index*2):((int)samples[index]-128)*256;
}
int wave_peak(const u8 *data,const Wave *w,u32 first,u32 last){
    if(first>=w->frames)return 0;
    int peak=0;
    /* Bounded work even when redrawing an eight MiB file in the VM. */
    u32 end=min(last,w->frames),step=max(1,((int)end-(int)first)/256);
    for(u32 i=first;i<end;i+=step)for(u32 ch=0;ch<w->channels;ch++)
        peak=max(peak,abs_i(channel(data+w->data,w,i*w->channels+ch)));
    return peak;
}
/* Exact rational source position in 1 / PCM_OUT frames, avoiding sample-rate
 * drift. Last frame is replicated as the interpolation endpoint. */
u32 wave_render(const u8 *data,const Wave *w,u64 *clock,int percent,i16 *out,u32 frames){
    const u8 *s=data+w->data;
    u32 i=0;percent=clamp(percent,0,100);
    for(;i<frames&&*clock<(u64)w->frames*PCM_OUT;i++){
        u32 index=*clock/PCM_OUT;
        int r=*clock%PCM_OUT;
        u32 next=index+(index+1<w->frames);
        for(u32 ch=0;ch<w->channels;ch++){
            int a=channel(s,w,index*w->channels+ch);
            int b=channel(s,w,next*w->channels+ch);
            int interpolated=(a*(PCM_OUT-r)+b*r)/PCM_OUT;
            out[2*i+ch]=(i16)(interpolated*percent/100);
        }
        if(w->channels==1)out[2*i+1]=out[2*i];
        *clock+=w->hz;
    }
    memset(out+2*i,0,4*(frames-i));
    return i;
}
