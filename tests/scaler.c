/* Ensure that the exact framebuffer left by a dirty cursor update is the
 * same as a full refresh, including scan-line padding and RGB hardware. */
#include "gfx.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static BootInfo host;
BootInfo *boot=&host;
int sw,sh,screen_scale,screen_light;
Color *pixels;
static Color *frame,*reference;

static void compare(int pitch){
    size_t size=(size_t)pitch*host.height*4;
    host.framebuffer=(u64)reference;
    present(SCREEN);
    assert(!memcmp(frame,reference,size));
    for(u32 y=0;y<host.height;y++){
        for(int k=host.width;k<pitch;k++)assert(frame[pitch*y+k]==0x98989898);
    }
    host.framebuffer=(u64)frame;
}
static void test(int w,int h){
    int pitch=w+11;
    size_t bytes=(size_t)pitch*h*4;
    frame=malloc(bytes);reference=malloc(bytes);
    assert(frame&&reference);
    host=(BootInfo){.width=w,.height=h,.pitch=pitch,.framebuffer=(u64)frame};
    int min_scale=minimum_scale(),max_scale=maximum_scale();
    assert(min_scale>=100&&min_scale<=max_scale&&max_scale<=200);
    for(screen_scale=min_scale;screen_scale<=max_scale;screen_scale+=25){
        sw=w*100/screen_scale;sh=h*100/screen_scale;
        assert(sw*sh<=1920*1200&&sw>=800&&sh>=600);
        pixels=calloc(sw*sh,sizeof(Color));assert(pixels);
        display_map();
        for(int i=0;i<sw*sh;i++)pixels[i]=(i*872923u)&0xffffff;
        for(int rgb=0;rgb<=1;rgb++){
            screen_light=rgb?71:100;host.rgb=rgb;
            memset(frame,0x98,bytes);memset(reference,0x98,bytes);
            present(SCREEN);
            Color first=rgb?mix(0,pixels[0],71*256/100):pixels[0];
            if(rgb)first=(first>>16)|((first&255)<<16)|(first&0xff00);
            assert(frame[0]==first);
            if(!rgb)assert(frame[(h-1)*pitch+w-1]==pixels[sw*sh-1]);
            Rect tests[]={box(0,0,1,1),box(sw-41,sh-47,55,59),box(-37,sh-23,56,56),
                         box(sw/2,sh/2,29,29),box(sw-1,-5,5,6),box(-55,-36,33,12)};
            for(int i=0;i<COUNT(tests);i++){
                Rect t=intersect(tests[i],SCREEN);
                for(int y=t.y;y<bottom(t);y++)for(int x=t.x;x<right(t);x++)pixels[y*sw+x]^=0x3a7291;
                present(tests[i]);
            }
            compare(pitch);
        }
        free(pixels);
    }
    printf("Output %d x %d, %d to %d%% verified, RGB + BGR\n",w,h,min_scale,max_scale);
    free(frame);free(reference);
}
int main(void){
    assert(!display_minimum(1920,480)&&!display_minimum(4000,2000)&&!display_minimum(5120,4320));
    test(800,600);test(1024,768);test(1366,768);test(1440,900);test(1920,1080);
    test(1919,1199);test(2560,1440);test(3440,1440);test(3840,2160);test(3840,2400);
    puts("PASS display extents, fractional and integer scales, pitch, both pixel orders and partial updates");
}
