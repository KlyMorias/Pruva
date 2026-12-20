#include "textops.h"

/* Replacement keeps Turkish dotted and dotless I distinct. The fuzzy
 * launcher search deliberately folds both to a Latin i for convenience. */
static u32 fold(u32 c,bool exact){
    if(exact)return c;
    if(c=='I')return 0x131;
    if(c==0x131)return c;
    if(c==0x130)return 'i';
    return lower_ch(c);
}
static bool scan(const char *s,const char *term,bool exact,int *pos,Match *found){
    if(!*term)return false;
    const char *p=s+*pos;
    while(*p){
        const char *a=p,*b=term;
        while(*a&&*b){
            u32 x=fold(utf8_next(&a),exact),y=fold(utf8_next(&b),exact);
            if(x!=y)break;
            if(!*b){
                *found=(Match){p-s,a-s};*pos=a-s;return true;
            }
        }
        utf8_next(&p);
    }
    return false;
}
Search text_search(const char *s,const char *term,bool exact,int from,bool backwards){
    Search r={0};
    Match m={0},first={0},last={0};
    int pos=0;
    while(scan(s,term,exact,&pos,&m)){
        if(!r.count)first=m;
        r.count++;
        if(backwards?(m.end<=from):(!r.index&&m.start>=from)){
            r.selected=m;r.index=r.count;
        }
        last=m;
    }
    if(r.count&&!r.index){
        r.selected=backwards?last:first;
        r.index=backwards?r.count:1;
    }
    return r;
}
int text_replace_all(const char *s,const char *term,const char *replacement,bool exact,char *dst,int size){
    /* A separate scratch destination makes overflow an all-or-nothing
     * failure. In particular do not search newly inserted text. */
    if(size<1||!dst||dst==s)return -1;
    int n=strlen(replacement),out=0,pos=0,prior=0,total=0;
    Match m;
    while(scan(s,term,exact,&pos,&m)){
        int keep=m.start-prior;
        if(keep>=size-out||n>=size-out-keep)return -1;
        memcpy(dst+out,s+prior,keep);out+=keep;
        memcpy(dst+out,replacement,n);out+=n;
        prior=m.end;total++;
    }
    int tail=strlen(s+prior);
    if(tail>=size-out)return -1;
    memcpy(dst+out,s+prior,tail+1);
    return total;
}
static bool space(u32 c){return c<=32||c==160||c==0x2002||c==0x2003||c==0x202f;}
static int cat(const char *s,int pos){
    const char *p=s+pos;u32 c=utf8_next(&p);
    if(space(c))return 0;
    if(c>=0x2000&&c<=0x206f)return 1;
    if((c>='0'&&c<='9')||(c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='_'||c>=128)return 2;
    return 1;
}
int word_left(const char *s,int pos){
    while(pos&&cat(s,prev_char(s,pos))==0)pos=prev_char(s,pos);
    if(!pos)return 0;
    int kind=cat(s,prev_char(s,pos));
    while(pos&&cat(s,prev_char(s,pos))==kind)pos=prev_char(s,pos);
    return pos;
}
int word_right(const char *s,int pos){
    int kind=cat(s,pos);
    while(s[pos]&&cat(s,pos)==kind)pos=next_char(s,pos);
    while(s[pos]&&cat(s,pos)==0)pos=next_char(s,pos);
    return pos;
}
