#include "office.h"
#include "input.h"
const u32 rich_palette[RICH_COLORS]={
    0x172435,0x526075,0x315da8,0x693ba9,0xa13767,0xb92932,0xb95816,0x08756b,0x366926,0x000000
};
const u8 rich_points[RICH_SIZES]={0,9,10,11,12,14,16,20,26};
int rich_point(int points){
    if(points<=0)return 0;
    int found=1;
    for(int i=2;i<RICH_SIZES;i++)if(abs_i(rich_points[i]-points)<abs_i(rich_points[found]-points))found=i;
    return found<<10;
}
int rich_tone(u32 rgb){
    int best=0,cost=1000000;
    for(int k=0;k<RICH_COLORS;k++){
        int d=0;
        for(int b=0;b<24;b+=8){
            int v=(int)((rgb>>b)&255)-(int)((rich_palette[k]>>b)&255);d+=v*v;
        }
        if(d<cost){cost=d;best=k;}
    }
    return best<<6;
}
static bool valid_run(int style){
    return !(style&~R_FLAGS)&&rich_color(style)<RICH_COLORS&&rich_size(style)<RICH_SIZES;
}
static bool valid_para(int mode){
    return (mode&P_STYLE)<=P_QUOTE&&(mode&P_ALIGN)!=P_ALIGN&&(mode&P_LIST)!=P_LIST;
}
static bool safe_text(const char *s,int n,const RichText *d){
    const char *p=s;
    while(p<s+n){
        int i=p-s;
        u8 a=*p;
        int bytes=a>=240?4:a>=224?3:a>=192?2:1;
        if(n-i<bytes)return false;
        u32 c=utf8_next(&p);
        if(p-s!=i+bytes||c==0xfffd||c>=0x110000||(c<32&&c!='\v'&&c!='\n'&&c!='\t')||
           (c>=127&&c<=159)||c==0xfffe||c==0xffff)return false;
        if(d){
            if(!valid_run(d->run[i])||!valid_para(d->para[i])||
               (i&&s[i-1]!='\n'&&d->para[i]!=d->para[i-1]))return false;
            for(int k=1;k<bytes;k++)if(d->run[i+k]!=d->run[i]||d->para[i+k]!=d->para[i])return false;
        }
    }
    return true;
}
bool rich_valid(const RichText *d){
    if(!d||d->length<0||d->length>=RICH_CAP)return false;
    int n=d->length;
    return d->text[n]==0&&valid_run(d->run[n])&&valid_para(d->para[n])&&
        (!n||d->text[n-1]=='\n'||d->para[n-1]==d->para[n])&&safe_text(d->text,n,d);
}
int rich_start(const RichText *d,int p){
    p=clamp(p,0,d->length);
    while(p&&d->text[p-1]!='\n')p--;
    return p;
}
int rich_end(const RichText *d,int p){
    p=clamp(p,0,d->length);
    while(p<d->length&&d->text[p]!='\n')p++;
    return p;
}
static bool boundary(const RichText *d,int pos){
    return pos>=0&&pos<=d->length&&(d->text[pos]&0xc0)!=0x80;
}
void rich_style(RichText *d,int a,int b,int mask,int value){
    if(a>b||!boundary(d,a)||!boundary(d,b))return;
    for(int i=a;i<b;i++){
        int s=(d->run[i]&~mask)|(value&mask);
        if(valid_run(s))d->run[i]=s;
    }
}
void rich_paragraph(RichText *d,int a,int b,int mask,int value){
    if(a>b||!boundary(d,a)||!boundary(d,b))return;
    int start=rich_start(d,a),end=rich_end(d,b>a?b-1:b);
    for(int i=start;i<=end;i++){
        int s=(d->para[i]&~mask)|(value&mask);
        if(valid_para(s))d->para[i]=s;
    }
}
/* Append complete runs during import. The caller supplies one paragraph
 * style for the whole paragraph and its delimiter. */
bool rich_append(RichText *d,const char *s,int bytes,u16 style,u8 para){
    int n=d->length;
    if(bytes<0||bytes>=RICH_CAP-n||!valid_run(style)||!valid_para(para)||!safe_text(s,bytes,NULL))return false;
    memcpy(d->text+n,s,bytes);
    d->length+=bytes;d->text[d->length]=0;
    memset(d->para+n,para,bytes+1);
    for(int i=n;i<=d->length;i++)d->run[i]=style;
    return true;
}
/* Replace a range with plain UTF-8. Callers provide a disjoint source.
 * Splitting a heading starts body text. Splitting a list continues the
 * same list. Joining lines inherits the first paragraph's formatting. */
bool rich_insert(RichText *d,int a,int b,const char *s,int bytes,u16 style,u8 first){
    if(a>b||!boundary(d,a)||!boundary(d,b)||bytes<0||bytes>=RICH_CAP-d->length+(b-a)||
       !valid_run(style)||!valid_para(first)||!safe_text(s,bytes,NULL))return false;
    int tail=d->length-b+1;
    memmove(d->text+a+bytes,d->text+b,tail);
    memmove(d->run+a+bytes,d->run+b,sizeof(u16)*tail);
    memmove(d->para+a+bytes,d->para+b,tail);
    memcpy(d->text+a,s,bytes);
    d->length+=a+bytes-b;
    u8 mode=first;
    for(int i=rich_start(d,a);i<a;i++)d->para[i]=first;
    for(int i=a;i<a+bytes;i++){
        d->run[i]=style;d->para[i]=mode;
        if(d->text[i]=='\n')mode&=P_LIST|P_ALIGN;
    }
    int p=a+bytes;
    memset(d->para+p,mode,rich_end(d,p)-p+1);
    if(p==d->length)d->run[p]=style;
    return true;
}
