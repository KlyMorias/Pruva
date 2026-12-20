#include "record.h"
#include "wave.h"
#include <math.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static Recording r;

static void pcm(bool stereo){
    enum { SAMPLES=18*48000,STEP=3457 };
    i16 *signal=malloc(SAMPLES*4);
    assert(signal);
    for(int k=0;k<SAMPLES;k++){
        double t=k*2*3.141592653589793/48000;
        int s=lrint(13500*sin(t*997)+13000*cos(t*12000));
        signal[2*k]=s+(stereo?1200:0);
        signal[2*k+1]=s;
    }
    record_init(&r,stereo,RECORD_MAX);
    for(int k=0;k<SAMPLES;k+=STEP)
        assert(record_pcm(&r,signal+2*k,min(STEP,SAMPLES-k)));
    int bytes=stereo?SAMPLES*4:SAMPLES/3*2,n=bytes+44;
    assert(r.bytes==bytes&&r.peak>=13000&&r.columns==900);
    u8 *wave=malloc(n);
    RecordSource src={.rec=&r};
    for(int k=0;k<n;){
        int a=min(n-k,k<100?7:63007);
        assert(record_read(&src,wave+k,a));k+=a;
    }
    assert(!record_read(&src,wave,1));
    Wave info;
    assert(wave_parse(wave,n,&info)&&info.hz==(stereo?48000:16000)&&info.channels==(stereo?2:1));
    assert(info.frames==(u32)(stereo?SAMPLES:SAMPLES/3));
    if(stereo)assert(!memcmp(wave+44,signal,bytes));
    else{
        const i16 *in=(i16*)(wave+44);
        double energy=0;
        for(int i=100;i<SAMPLES/3;i++){
            double err=in[i]-13500*sin((3*i+2-31)*997.0*2*3.141592653589793/48000);
            energy+=err*err;
        }
        double residual=sqrt(energy/(SAMPLES/3-100));
        printf("16 kHz speech RMS error %.2f (input with a 13,000-amplitude ultrasonic component relative to output Nyquist)\n",residual);
        assert(residual<50);
    }
    free(wave);free(signal);record_reset(&r);
    assert(!r.parts[0]&&!r.bytes);
}
int main(void){
    pcm(false);pcm(true);
    i16 extreme[8192];
    for(int i=0;i<COUNT(extreme);i++)extreme[i]=(i%4)?-32768:32767;
    record_init(&r,false,2103);
    assert(!record_pcm(&r,extreme,4096)&&r.bytes==2102);
    record_gap(&r);assert(!r.phase&&!r.level);
    record_reset(&r);record_init(&r,true,RECORD_MAX);
    for(int i=0;i<RECORD_MAX/(4096*4)-1;i++)assert(record_pcm(&r,extreme,4096));
    assert(!record_pcm(&r,extreme,4096)&&r.bytes==RECORD_MAX);
    assert(!record_pcm(&r,extreme,4));
    record_reset(&r);
    puts("PASS capture decimation, 48 kHz stereo, split WAVE reads, peak ring and 48 MiB limit");
}
