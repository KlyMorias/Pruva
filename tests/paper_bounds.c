/* Regression tests for the public PDF worker's limits and reuse of its
 * fixed memory arena across page navigation and orientation changes. */
#include "paper.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static u8 *file(const char *path,u32 *size){
    FILE *f=fopen(path,"rb");assert(f&&!fseek(f,0,SEEK_END));
    long n=ftell(f);assert(n>0&&n<PAPER_BYTES);rewind(f);
    u8 *p=malloc(n);assert(p&&fread(p,1,n,f)==(size_t)n&&!fclose(f));
    *size=n;return p;
}
int main(void){
    enum { CAP=32<<20,W=444,H=278 };
    u32 bytes,regular,bold;
    u8 *document=file("media/Pruva.pdf",&bytes);
    u8 *font=file("media/fonts/DejaVuSans.ttf",&regular);
    u8 *heavy=file("media/fonts/DejaVuSans-Bold.ttf",&bold);
    u8 *memory=malloc(CAP);
    u32 *frame=malloc((W*H+2)*sizeof(u32));
    PaperPage *page=malloc(sizeof *page);
    assert(memory&&frame&&page);
    u32 original=crc32(document,bytes);
    Book *book=NULL;
    assert(paper_open(&book,document,PAPER_BYTES+1,memory,CAP)==PAPER_LIMIT&&!book);
    assert(paper_open(&book,document,bytes,memory,100)==PAPER_MEMORY&&!book);
    assert(paper_open(&book,document,bytes,memory+1,CAP-1)==PAPER_MEMORY&&!book);
    assert(paper_open(&book,NULL,bytes,memory,CAP)==PAPER_FORMAT&&!book);
    assert(paper_open(&book,document,bytes/2,memory,CAP)<0&&!book);
    assert(!paper_open(&book,document,bytes,memory,CAP)&&book);
    int pages=paper_count(book);
    assert(pages>=2&&pages<=PAPER_PAGES&&paper_bold(book,heavy,bold));
    assert(paper_render(book,-1,0,font,regular,frame,W,H,page)==PAPER_NO_PAGE);
    assert(paper_render(book,pages,0,font,regular,frame,W,H,page)==PAPER_NO_PAGE);
    assert(paper_render(book,0,45,font,regular,frame,W,H,page)==PAPER_LIMIT);
    assert(paper_render(book,0,90,font,regular,frame,4097,2,page)==PAPER_LIMIT);
    assert(paper_render(book,0,180,font,regular,frame,4096,4096,page)==PAPER_LIMIT);
    assert(paper_render(book,0,0,font,regular,frame,0,H,page)==PAPER_LIMIT);
    u32 sums[PAPER_PAGES][4]={0};
    for(int iteration=0;iteration<2;iteration++){
        for(int i=0;i<pages;i++)for(int j=0;j<4;j++){
            int a=iteration?pages-1-i:i;
            int rot=iteration?3-j:j,w=rot%2?H:W,h=rot%2?W:H;
            frame[0]=frame[1+W*H]=0xcacacaca;
            assert(paper_render(book,a,90*rot,font,regular,frame+1,w,h,page)==PAPER_OK);
            assert(frame[0]==0xcacacaca&&frame[1+W*H]==0xcacacaca);
            assert(page->page==(u32)a&&page->pages==(u32)pages&&page->count<=PAPER_LETTERS);
            for(u32 k=0;k<page->count;k++){
                PaperLetter g=page->text[k];
                assert(g.x+g.w<=w&&g.y+g.h<=h);
            }
            u32 c=crc32(frame+1,W*H*4);
            c=crc32_more(c,page,offsetof(PaperPage,text)+page->count*sizeof(PaperLetter));
            if(iteration)assert(sums[a][rot]==c);
            else sums[a][rot]=c;
        }
    }
    assert(original==crc32(document,bytes));
    printf("Paper: limits, bounded letters, %d repeat renders, stable pixels and unchanged document: PASS\n",pages*8);
    free(frame);free(page);free(memory);free(heavy);free(font);free(document);
}
