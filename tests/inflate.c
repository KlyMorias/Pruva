#include "inflate.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
typedef struct {u8 *p,*end;} Bytes;
static int take(void *ptr){Bytes *b=ptr;return b->p>=b->end?-1:*b->p++;}
static bool give(void *ptr,const u8 *data,u32 n){
    Bytes *b=ptr;assert(n<=(u32)(b->end-b->p));
    memcpy(b->p,data,n);b->p+=n;return true;
}
static bool run(u32 format,u8 *input,u32 n,u8 *clear,u32 size){
    u32 written;
    if(format)return gunzip(input,n,clear,size,&written)&&written==size;
    Bytes in={input,input+n},out={clear,clear+size};
    return zlib_stream(take,&in,give,&out,size)&&out.p==out.end;
}
int main(void){
    u32 info[3];int tests=0;
    while(fread(info,1,sizeof info,stdin)==sizeof info){
        u32 kind=info[0],n=info[1],size=info[2];
        assert(n>0&&n<=1<<20&&size<=1<<20);
        u8 *input=malloc(n),*plain=malloc(size+1),*clear=malloc(size+1);
        assert(fread(input,1,n,stdin)==n&&fread(plain,1,size,stdin)==size);
        assert(run(kind,input,n,clear,size));
        assert(!memcmp(clear,plain,size));
        if(!kind){
            u32 written=0;
            assert(zlib_unpack(input,n,clear,size+1,&written)&&written==size);
            assert(!memcmp(clear,plain,size));
            u8 *buf=malloc(2*size+64);
            u32 packed=zlib_pack(plain,size,buf,2*size+64);
            assert(packed>=8&&run(0,buf,packed,clear,size));
            assert(!memcmp(clear,plain,size));
            assert(!zlib_pack(plain,size,buf,packed-1));
            assert(!zlib_unpack(buf,packed-1,clear,size+1,&written));
            free(buf);
        }
        if(size)assert(!run(kind,input,n,clear,size-1));
        assert(!run(kind,input,n-1,clear,size));
        for(int j=0;j<18;j++){
            u32 i=rand()%n;
            int change=1<<(rand()%8);input[i]^=change;
            (void)run(kind,input,n,clear,size);
            input[i]^=change;
            (void)run(kind,input,rand()%n,clear,size);
        }
        tests++;free(input);free(plain);free(clear);
    }
    assert(tests>24);
    printf("DEFLATE: %d stored, fixed, dynamic, gzip, zlib streams and %d mutations: PASS\n",tests,tests*36);
}
