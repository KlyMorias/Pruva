#include "typeface.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
int main(int argc,char **argv){
    assert(argc==2);
    FILE *in=fopen(argv[1],"rb");assert(in);
    assert(!fseek(in,0,SEEK_END));u32 n=ftell(in);rewind(in);
    u8 *data=malloc(n);assert(fread(data,1,n,in)==n&&!fclose(in));
    Typeface f;assert(typeface_open(&f,data,n));Outline o;
    int count=0;
    for(int i=0;i<f.count;i++){
        assert(typeface_outline(&f,i,&o));
        for(int j=0;j<o.contours;j++)assert(o.ends[j]>(j?o.ends[j-1]:0)&&o.ends[j]<=o.points);
    }
    for(unsigned i=1;i<=0x10ffff;i++){
        int g=typeface_index(&f,i);
        if(!g)continue;
        assert(typeface_outline(&f,g,&o));
        printf("%u %d %d %d %d\n",i,g,typeface_width(&f,g),o.points,o.contours);
        count++;
    }
    assert(count>500&&!typeface_outline(&f,-1,&o)&&!typeface_outline(&f,f.count,&o));
    for(int j=0;j<25000;j++){
        u32 i=rand()%n;
        if(j%3==0)i%=380;
        u8 mask=1u<<(rand()%8);data[i]^=mask;
        if(typeface_open(&f,data,j%5?n:rand()%n)){
            int g=j%2?typeface_index(&f,rand()%65536):rand()%f.count;
            (void)typeface_outline(&f,g,&o);(void)typeface_width(&f,g);
        }
        data[i]^=mask;
    }
    free(data);
}
