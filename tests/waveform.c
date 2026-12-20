#include "wave.h"
#include <assert.h>
#include <stdio.h>
static void u16at(u8 *p,u16 v){p[0]=v;p[1]=v>>8;}
static void u32at(u8 *p,u32 v){u16at(p,v);u16at(p+2,v>>16);}
int main(void){
    u8 buf[512];
    i16 output[1024];
    Wave w;
    unsigned cases=0,bad=0;
    const u32 rates[]={8000,16000,22050,24000,44100,48000,96000};
    for(int r=0;r<COUNT(rates);r++)for(int depth=8;depth<=16;depth+=8)for(int channels=1;channels<=2;channels++){
        const u32 hz=rates[r],width=depth*channels/8,frames=67,bytes=frames*width;
        const int len=54+bytes;
        memset(buf,0,sizeof buf);
        memcpy(buf,"RIFF",4);u32at(buf+4,len-8);
        memcpy(buf+8,"WAVEJUNK",8);u32at(buf+16,1);buf[20]=43;
        memcpy(buf+22,"fmt ",4);u32at(buf+26,16);u16at(buf+30,1);u16at(buf+32,channels);
        u32at(buf+34,hz);u32at(buf+38,width*hz);u16at(buf+42,width);u16at(buf+44,depth);
        memcpy(buf+46,"data",4);u32at(buf+50,bytes);
        for(u32 i=0;i<frames;i++){
            u8 *p=buf+54+i*width;
            if(depth==16){u16at(p,0x8000);if(channels==2)u16at(p+2,0x7fff);}
            else if(channels==2)p[1]=255;
        }
        assert(wave_parse(buf,len,&w)&&w.hz==hz&&w.frames==frames);
        assert(wave_peak(buf,&w,0,frames)==32768);
        assert(wave_header(buf,54,len,&w)&&w.data==54&&w.frames==frames);
        for(int cut=0;cut<54;cut++)assert(!wave_header(buf,cut,len,&w));
        u64 t=0;
        int count=wave_render(buf,&w,&t,100,output,512);
        assert(count==(int)((frames*PCM_OUT+hz-1)/hz));
        for(int i=0;i<512;i++){
            assert(output[i*2]==(i<count?-32768:0));
            assert(output[i*2+1]==(i<count?(channels==1?-32768:(depth==16?32767:32512)):0));
        }
        cases++;
        for(int j=0;j<len;j++){
            assert(!wave_parse(buf,j,&w));bad++;
            for(int shift=1;shift<256;shift*=2){
                buf[j]^=shift;
                if(wave_parse(buf,len,&w)){
                    t=0;
                    wave_render(buf,&w,&t,74,output,512);
                    wave_peak(buf,&w,0,w.frames);
                }else bad++;
                buf[j]^=shift;
            }
        }
        for(int j=8;j<len;j++){u32at(buf+4,j-8);assert(!wave_parse(buf,j,&w));}
    }
    printf("WAV/PCM: %u formats, stereo levels, sample counts and %u invalid cases: PASS\n",cases,bad);
}
