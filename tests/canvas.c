#include "canvas.h"
#include "png.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>

static void encode(int w,int h){
    Canvas c={0};assert(canvas_begin(&c,w,h,NULL));Plane *p=canvas_now(&c);
    for(int i=0;i<w*h;i++){
        int x=i%w,y=i/w;
        p->data[i]=(((x+y*3)&255)<<16)|(((x*7+y+39)&255)<<8)|((x^y)&255);
    }
    const int cap=8<<20;
    u8 *data=malloc(cap);
    assert(data);
    for(int i=0;i<2;i++){
        u32 (*encode)(const Plane *,u8 *,u32)=i?canvas_png:canvas_bmp;
        u32 bytes=encode(p,data,cap);assert(bytes>54&&bytes<cap);
        if(i){
            Color *other=malloc(w*h*4);
            assert(other&&png_scaled(data,bytes,other,w,h));
            assert(!memcmp(p->data,other,w*h*4));
            free(other);
        }
        char file[80];
        snprintf(file,sizeof file,".work/ink/plane-%d-%d.%s",w,h,i?"png":"bmp");
        FILE *f=fopen(file,"wb");
        assert(f&&fwrite(data,1,bytes,f)==bytes&&!fclose(f));
        assert(!encode(p,data,53));
        if(bytes<100000){
            u8 *space=malloc(bytes-1);assert(space);
            assert(!encode(p,space,bytes-1));free(space);
            assert(encode(p,data,bytes)==bytes);
        }
    }
    free(data);canvas_close(&c);
}
int main(void){
    Canvas c={0};assert(!canvas_copy(&c));
    assert(!canvas_begin(&c,0,0,NULL)&&!canvas_begin(&c,4097,1,NULL)&&!canvas_begin(&c,4096,4096,NULL));
    assert(canvas_begin(&c,5,4,NULL));
    assert(!canvas_fill(&c,-1,0,0));
    for(int y=0;y<4;y++)canvas_now(&c)->data[y*5+1]=0;
    assert(canvas_fill(&c,0,3,0xff4400));assert(c.count==2);
    assert(canvas_fill(&c,0,3,0xff4400)&&c.count==2);
    for(int i=0;i<20;i++)assert(canvas_now(&c)->data[i]==(i%5==0?0xff4400:i%5==1?0:0xffffff));
    assert(!canvas_crop(&c,box(0,0,6,3))&&!canvas_crop(&c,box(4,1,2,3)));
    assert(canvas_crop(&c,box(0,1,2,3))&&canvas_rotate(&c,false));
    Plane *p=canvas_now(&c);assert(p->w==3&&p->h==2&&p->data[0]==0xff4400&&p->data[5]==0);
    assert(canvas_step(&c,-1)&&canvas_now(&c)->w==2);
    assert(canvas_step(&c,1)&&canvas_now(&c)->w==3);
    assert(canvas_step(&c,-1)&&canvas_rotate(&c,true)&&!canvas_step(&c,1));
    p=canvas_now(&c);assert(p->data[0]==0&&p->data[1]==0xff4400);
    canvas_blocks(p,box(0,0,2,3),2);
    for(int i=0;i<6;i++)assert(p->data[i]==0x7f2200);
    for(int i=0;i<35;i++){
        assert(canvas_copy(&c));canvas_now(&c)->data[0]=i;
        assert(c.bytes<=CANVAS_RAM&&c.count<=CANVAS_STEPS&&c.index+1==c.count);
        assert(c.index&&canvas_before(&c)->data[0]==(u32)(i?i-1:0x7f2200));
    }
    assert(canvas_begin(&c,2560,1024,NULL));
    assert(canvas_fill(&c,500,1,0x2244dd));
    for(int i=0;i<8;i++){
        assert(canvas_rotate(&c,false)&&c.bytes<=CANVAS_RAM&&c.count<=3);
        assert(canvas_now(&c)->data[CANVAS_PIXELS-1]==0x2244dd);
    }
    canvas_close(&c);assert(!c.count&&!c.bytes&&!canvas_step(&c,1));
    encode(1,1);encode(1,4096);encode(4096,1);encode(73,81);encode(641,359);encode(1920,1080);
    puts("Canvas transforms, history, memory limits and native PNG round trips passed");
    return 0;
}
