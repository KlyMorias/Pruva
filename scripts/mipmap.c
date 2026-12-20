/* Build the same small, opaque preview used by every wallpaper selector.
 * Keep the unmodified PNG alongside it. Exercise Pruva's own reader when
 * compiling the boot image and average linear blocks only for thumbnails. */
#include "png.h"
#include <stdlib.h>
#include <stdio.h>

int main(int argc,char **argv){
    if(argc!=2)return 2;
    FILE *f=fopen(argv[1],"rb");
    if(!f||fseek(f,0,SEEK_END))return 1;
    long n=ftell(f);
    if(n<33||n>(4<<20)||fseek(f,0,SEEK_SET))return 1;
    u8 *src=malloc(n);
    if(!src||fread(src,1,n,f)!=(size_t)n)return 1;
    fclose(f);
    int w,h;
    if(!png_size(src,n,&w,&h)||w<4||h<4)return 1;
    u32 *pixels=malloc(w*h*4);
    if(!pixels||!png_decode(src,n,pixels,w,h))return 1;
    for(int y=0;y<h;y+=4)for(int x=0;x<w;x+=4){
        int r=0,g=0,b=0,k=0;
        for(int row=y;row<min(y+4,h);row++)for(int col=x;col<min(x+4,w);col++){
            u32 c=pixels[row*w+col];r+=(c>>16)&255;g+=(c>>8)&255;b+=c&255;k++;
        }
        u32 c=((r+k/2)/k<<16)|((g+k/2)/k<<8)|((b+k/2)/k);
        if(fwrite(&c,4,1,stdout)!=1)return 1;
    }
    free(pixels);free(src);
    return fflush(stdout)?1:0;
}
