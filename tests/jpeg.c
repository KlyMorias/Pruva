#include "jpeg.h"
#include <stdio.h>
#include <assert.h>
#include <stdlib.h>
static int tests,mutations;
static double worst;
static int maxerr;
static void test(u8 *jpg,int n,int w,int h,int progressive,int orientation,u8 *rgb){
    int dw=orientation>4?h:w,dh=orientation>4?w:h;
    u32 *dest=malloc(dw*dh*4);
    assert(dest);
    JpegInfo info;
    if(!jpeg_decode(jpg,n,NULL,0,0,&info)||!jpeg_decode(jpg,n,dest,dw,dh,&info)){
        fprintf(stderr,"Failure %d %dx%d size=%d progress=%d orientation=%d\n",tests,w,h,n,progressive,orientation);
        abort();
    }
    assert(info.orientation==orientation&&info.progressive==progressive&&info.width==dw&&info.height==dh);
    double total=0;
    int peak=0;
    for(int y=0;y<dh;y++)for(int x=0;x<dw;x++){
        int a=x,b=y;
        switch(orientation){
            case 2:a=w-1-x;break;
            case 3:a=w-1-x;b=h-1-y;break;
            case 4:b=h-1-y;break;
            case 5:a=y;b=x;break;
            case 6:a=y;b=h-1-x;break;
            case 7:a=w-1-y;b=h-1-x;break;
            case 8:a=w-1-y;b=x;break;
        }
        for(int k=0;k<3;k++){
            int v=(dest[x+y*dw]>>(16-8*k))&255;
            int d=abs(v-rgb[(b*w+a)*3+k]);
            if(d>peak)peak=d;
            total+=d;
        }
    }
    double mean=total/(w*h*3);
    if(mean>worst)worst=mean;
    if(peak>maxerr)maxerr=peak;
    if(mean>1.2||peak>12){
        fprintf(stderr,"Mismatch %d (%dx%d progress=%d orientation=%d) mean %.3f peak %d\n",tests,w,h,progressive,orientation,mean,peak);
        abort();
    }
    free(dest);
    u32 small[11*7];
    assert(jpeg_decode(jpg,n,small,11,7,NULL));
    assert(!jpeg_decode(jpg,n-1,small,11,7,NULL));
    assert(!jpeg_decode(jpg,n,small,0,7,NULL));
    if(w<=180&&h<=123){
        for(int i=0;i<125;i++){
            int pos=rand()%n;
            u8 v=jpg[pos];jpg[pos]^=1+rand()%255;
            jpeg_decode(jpg,i%7?n:rand()%n,small,11,7,NULL);mutations++;
            jpg[pos]=v;
        }
    }
    tests++;
}
int main(void){
    u32 params[5];
    while(fread(params,sizeof params,1,stdin)){
        u32 n=params[0],area=params[1]*params[2];
        assert(n<=JPEG_BYTES&&area<=JPEG_PIXELS);
        u8 *jpg=malloc(n),*rgb=malloc(area*3);
        assert(fread(jpg,1,n,stdin)==n&&fread(rgb,3,area,stdin)==area);
        test(jpg,n,params[1],params[2],params[3],params[4],rgb);
        free(rgb);free(jpg);
    }
    assert(tests>=80);
    printf("PASS %d JPEG streams, max mean channel error %.3f, worst pixel %d; %d mutations\n",tests,worst,maxerr,mutations);
}
