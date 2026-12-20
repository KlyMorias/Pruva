#include <stdio.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "codec.h"
static CodecPacket work;
CodecPacket *packet=&work;
static unsigned char *data;
static uint32_t size,reads;
extern void codec_request(void);
void exchange(void){
    assert(work.status==CODEC_NEED&&work.offset<size&&!(work.offset%CODEC_BLOCK));
    uint32_t count=size-work.offset;if(count>CODEC_BLOCK)count=CODEC_BLOCK;
    memcpy(work.input,data+work.offset,count);work.received=count;reads++;
}
static void read_position(uint32_t pos){
    work.command=CODEC_READ;work.target=pos;codec_request();
    assert(work.status==CODEC_OK&&work.count>0&&work.count<=CODEC_SAMPLES);
    assert(work.count==((work.frames-pos)>CODEC_SAMPLES?CODEC_SAMPLES:work.frames-pos));
}
int main(int argc,char **argv){
    assert(argc==3);
    FILE *f=fopen(argv[1],"rb");assert(f);
    assert(!fseek(f,0,SEEK_END));size=ftell(f);rewind(f);assert(size&&size<=64*1024*1024);
    data=malloc(size);assert(data&&fread(data,1,size,f)==size);fclose(f);
    work.format=atoi(argv[2]);work.command=CODEC_OPEN;work.bytes=size;
    int guard=0;do{
        codec_request();work.command=CODEC_SCAN;assert(++guard<1024);
    }while(work.status==CODEC_MORE);
    if(work.status!=CODEC_OK){free(data);return 3;}
    assert(work.channels>0&&work.channels<=2&&work.rate>=8000&&work.rate<=96000&&work.frames<8000000);
    uint32_t channels=work.channels,frames=work.frames;
    int16_t *pcm=malloc((size_t)frames*channels*2);assert(pcm);
    for(uint32_t at=0;at<frames;){
        read_position(at);
        memcpy(pcm+(size_t)at*channels,work.samples,(size_t)work.count*channels*2);
        if(at+work.count==frames)break;
        at+=work.count-(rand()%768);
    }
    for(int k=0;k<32;k++){
        uint32_t pos=k==0?0:k==1?frames-1:rand()%frames;
        read_position(pos);
        int worst=0;
        for(unsigned j=0;j<work.count*channels;j++){
            int err=abs(pcm[pos*channels+j]-work.samples[j]);
            if(err>worst)worst=err;
        }
        if(worst>1)fprintf(stderr,"Seek %u discrepancy %d\n",pos,worst);
        assert(worst<=1);
    }
    work.target=frames;codec_request();assert(work.status==CODEC_ERROR);
    printf("%u %u %u %u\n",work.rate,channels,frames,reads);
    assert(fwrite(pcm,2,frames*channels,stdout)==frames*channels);
    free(pcm);free(data);return 0;
}
