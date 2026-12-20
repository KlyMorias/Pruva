#include "../paper/inside.h"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
int main(int argc,char **argv){
    assert(argc>=2);
    FILE *f=fopen(argv[1],"rb");assert(f);fseek(f,0,SEEK_END);
    u32 n=ftell(f);rewind(f);
    u8 *data=malloc(n);assert(fread(data,1,n,f)==n&&fclose(f)==0);
    void *mem=malloc(32<<20);Book *b=NULL;
    int result=paper_open(&b,data,n,mem,32<<20);
    printf("open %d %d\n",result,paper_count(b));
    for(int j=0;j<paper_count(b);j++){
        int w,h;assert(paper_size(b,j,&w,&h));
        Token src=pdf_get(b,b->page[j].object,"Contents");
        if(src.kind==PDF_ARRAY){
            Scan list=members(src);
            src=pdf_resolve(b,pdf_read(b,&list,true));
        }
        StreamData c=pdf_decode(b,src);
        printf("page %d %d %u\n",w,h,c.n);
        b->used=b->base;
    }
    if(argc>2){
        for(int i=0;i<atoi(argv[2]);i++){
            u32 off=i%2?rand()%n:n-1-rand()%min(n,3500);
            u8 diff=1u<<(rand()%8);
            data[off]^=diff;
            (void)paper_open(&b,data,i%4?n:rand()%n,mem,32<<20);
            data[off]^=diff;
        }
    }
    free(mem);free(data);
}
