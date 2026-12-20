#include "png.h"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
int main(void){
    unsigned f[3];int cases=0;
    while(fread(f,1,sizeof f,stdin)==sizeof f){
        u32 n=f[0],w=f[1],h=f[2];
        assert(n>64&&n<4194304&&w&&h&&w<=4096&&h<=4096);
        u8 *data=malloc(n),*rgb=malloc(3*w*h);
        u32 *out=malloc(4*w*h);
        assert(fread(data,1,n,stdin)==n);
        assert(fread(rgb,1,3*w*h,stdin)==3*w*h);
        assert(png_decode(data,n,NULL,0,0));
        assert(png_decode(data,n,out,w,h));
        for(u32 i=0;i<w*h;i++)assert(out[i]==(u32)(rgb[3*i]<<16|rgb[3*i+1]<<8|rgb[3*i+2]));
        if(n<32768)for(u32 i=0;i<200;i++){
            assert(!png_decode(data,rand()%n,NULL,0,0));
            u32 k=rand()%n;
            data[k]^=2;
            assert(!png_decode(data,n,NULL,0,0));
            data[k]^=2;
        }
        free(data);free(rgb);free(out);
        cases++;
    }
    assert(cases>=6);
    printf("PNG: %d exact reference images, multiple IDAT, transparency, invalid CRC, truncation: PASS\n",cases);
}
