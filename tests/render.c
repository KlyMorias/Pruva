#include "paper.h"
#include "input.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static void *load(const char *path,u32 *len){
    FILE *f=fopen(path,"rb");assert(f);
    fseek(f,0,SEEK_END);*len=ftell(f);rewind(f);
    void *data=malloc(*len);assert(fread(data,1,*len,f)==*len&&!fclose(f));return data;
}
int main(int argc,char **argv){
    assert(argc>=6);
    u32 size,length;
    void *data=load(argv[1],&size),*font=load(argv[2],&length),*arena=malloc(34<<20);
    Book *book=NULL;int result=paper_open(&book,data,size,arena,34<<20);
    assert(!result&&book);
    u32 bold_length;
    void *bold=load("media/fonts/DejaVuSans-Bold.ttf",&bold_length);
    assert(paper_bold(book,bold,bold_length));
    int page=atoi(argv[3]),w,h,rotate=argc>6?atoi(argv[6]):0;
    assert(paper_size(book,page,&w,&h));
    if(rotate%180){int temp=w;w=h;h=temp;}
    if(argc>7){w*=atoi(argv[7]);h*=atoi(argv[7]);}
    PaperPage *p=malloc(sizeof *p);
    u32 *pixels=malloc(w*h*4);
    result=paper_render(book,page,rotate,font,length,pixels,w,h,p);
    printf("page %d result %d %dx%d count=%u omitted=%u\n",page,result,w,h,p->count,p->omitted);fflush(stdout);
    assert(result==0&&p->width==(u32)w&&p->height==(u32)h);
    FILE *raw=fopen(argv[4],"wb");assert(raw);
    assert(fwrite(pixels,4,w*h,raw)==(u32)(w*h)&&!fclose(raw));
    FILE *text=fopen(argv[5],"wb");assert(text);
    for(u32 i=0;i<p->count;i++){
        PaperLetter *g=p->text+i;
        assert(g->x+g->w<=w&&g->y+g->h<=h&&g->code<=0x10ffff);
        char s[5]={0};utf8_write(s,g->code);fputs(s,text);
    }
    assert(!fclose(text));free(data);free(font);free(arena);free(p);free(pixels);free(bold);
}
