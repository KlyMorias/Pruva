#include "zip.h"
#include "inflate.h"
#include <stdlib.h>
#include <assert.h>
#include <stdio.h>
typedef struct {u8 *start;u32 pos[ZIP_ENTRIES];} Files;
static const u8 *read_item(void *p,int i){
    Files *s=p;return s->start+s->pos[i];
}
static ZipIndex one,two;
static Files material;
static u8 decoded[ZIP_FILE],packed[ZIP_LIMIT];
static int good,rejected,mutations;
static bool read_archive(const u8 *src,u32 n){
    if(zip_index(&one,src,n))return false;
    if(!material.start)material.start=malloc(ZIP_TOTAL);
    u32 at=0;
    for(int i=0;i<one.count;i++){
        ZipEntry *e=one.entries+i;
        material.pos[i]=at;
        if(!zip_unpack(&one,i,src,n,material.start+at,ZIP_TOTAL-at))return false;
        at+=e->size;
    }
    assert(at==one.total);
    return true;
}
static void packet(u8 *raw,u32 size,bool expected){
    bool ok=read_archive(raw,size);
    if(ok!=expected){
        fprintf(stderr,"zip input %d bytes=%u got=%d, expected=%d\n",good+rejected,size,ok,expected);
        abort();
    }
    if(!ok){rejected++;return;}
    good++;
    assert(!zip_pack(&one,read_item,&material,packed,ZIP_LIMIT));
    assert(!zip_index(&two,packed,one.bytes));
    assert(two.count==one.count&&two.total==one.total);
    for(int i=0;i<two.count;i++){
        ZipEntry *a=one.entries+i,*b=two.entries+i;
        assert(a->folder==b->folder&&a->size==b->size&&!strcmp(a->path,b->path));
        assert(zip_unpack(&two,i,packed,two.bytes,decoded,sizeof decoded));
        assert(!memcmp(decoded,read_item(&material,i),a->size));
        if(a->size)assert(!zip_unpack(&two,i,packed,two.bytes,decoded,a->size-1));
    }
    assert(fwrite(&one.bytes,4,1,stdout)==1&&fwrite(packed,one.bytes,1,stdout)==1);
    if(size<4000&&one.total<8000){
        for(int j=0;j<720;j++){
            u32 k=rand()%size;
            u8 old=raw[k];raw[k]^=1+rand()%255;
            u32 use=j%8?size:rand()%size;
            if(!zip_index(&two,raw,use)){
                for(int i=0;i<two.count;i++)if(two.entries[i].size<9000)
                    zip_unpack(&two,i,raw,use,decoded,sizeof decoded);
            }
            mutations++;raw[k]=old;
        }
    }
}
int main(void){
    u32 hdr[2];
    while(fread(hdr,sizeof hdr,1,stdin)){
        u8 *src=malloc(hdr[0]);assert(src);
        assert(fread(src,hdr[0],1,stdin)==1);
        packet(src,hdr[0],hdr[1]);free(src);
    }
    assert(good>20&&rejected>15&&mutations>3000);
    free(material.start);
    fprintf(stderr,"PASS ZIP32 %d rebuilt, %d rejected and %d byte mutations\n",good,rejected,mutations);
}
