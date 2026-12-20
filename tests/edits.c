#include "textops.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    const char *s="İzmir, İZMİR ve izmir ırmak IRMAK.";
    Search a=text_search(s,"izmir",false,0,false);
    assert(a.count==3&&a.index==1&&a.selected.start==0&&a.selected.end==6);
    a=text_search(s,"izmir",false,a.selected.end,false);
    assert(a.count==3&&a.index==2&&a.selected.end-a.selected.start==7);
    a=text_search(s,"izmir",false,0,true);
    assert(a.index==3&&a.selected.end-a.selected.start==5);
    a=text_search(s,"izmir",false,a.selected.start,true);assert(a.index==2);
    a=text_search(s,"izmir",false,256,false);assert(a.index==1);
    assert(text_search(s,"İZMİR",true,0,false).count==1);
    assert(text_search(s,"irmak",false,0,false).count==0);
    assert(text_search(s,"ırmak",false,0,false).count==2);
    assert(text_search(s,"",false,0,false).count==0);
    char out[64],small[2]={0};
    assert(text_replace_all(s,"izmir","Ada",false,out,sizeof out)==3);
    assert(!strcmp(out,"Ada, Ada ve Ada ırmak IRMAK."));
    assert(text_replace_all("aAa","a","aa",false,out,7)==3&&!strcmp(out,"aaaaaa"));
    assert(text_replace_all("aAa","a","aa",false,out,6)<0);
    assert(text_replace_all("aaa","aa","",false,small,sizeof small)==1&&!strcmp(small,"a"));
    assert(text_replace_all(s,"z","",true,small,sizeof small)<0);
    assert(text_replace_all(s,"","",true,out,sizeof out)==0&&!strcmp(out,s));
    assert(word_left("gün ışığı",sizeof("gün ışığı")-1)==5);
    assert(word_right("gün ışığı",0)==5);
    assert(word_right("gün ışığı",5)==(int)sizeof("gün ışığı")-1);
    assert(word_left("gün ışığı",5)==0);
    puts("Text editor: Turkish case pairs, wrap, reverse, UTF-8 word traversal, bounded bulk replacement: PASS");
}
