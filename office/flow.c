#include "flow.h"
#include "input.h"

int rich_points_for(int run,int paragraph){
    int size=rich_size(run);
    if(size)return rich_points[size];
    static const int base[]={11,26,20,16,12};
    return base[paragraph&P_STYLE];
}
bool rich_bold(int run,int paragraph){
    int s=paragraph&P_STYLE;
    return (run&R_BOLD)||s==P_TITLE||s==P_HEAD||s==P_SUBHEAD;
}
bool rich_italic(int run,int paragraph){
    return (run&R_ITALIC)||(paragraph&P_STYLE)==P_QUOTE;
}
static bool white(u32 c){return c==' '||c=='\n'||c=='\t'||c=='\v';}
bool rich_flow(RichLayout *layout,const RichText *d,const RichMetrics *m){
    layout->count=layout->pages=layout->words=layout->characters=0;
    if(!layout->lines||!m->advance||m->width<=2*m->margin+2*m->indent||
       m->height<=m->bottom+m->top||d->length<0||d->length>=RICH_CAP)return false;
    bool word=false;
    for(const char *s=d->text;*s;){
        u32 c=utf8_next(&s);
        if(!white(c)&&!word)layout->words++;
        word=!white(c);layout->characters++;
    }
    int pos=0,page=0,y=m->top,number=0;
    bool paragraph=true;
    while(pos<=d->length){
        if(layout->count>=layout->capacity)return false;
        int mode=d->para[pos],cls=mode&P_STYLE;
        int indent=m->indent*((!!(mode&P_LIST))+(cls==P_QUOTE));
        int room=m->width-2*m->margin-indent;
        if(paragraph){
            if(mode&P_NUMBER)number++;
            else number=0;
        }
        int i=pos,next=pos,last=-1,span=0,h=0,cut_width=0,cut_h=0;
        while(i<d->length&&d->text[i]!='\n'&&d->text[i]!='\v'){
            const char *p=d->text+i;
            u32 c=utf8_next(&p);
            int size=0,dx=m->advance(m->context,c,d->run[i],mode,&size);
            if(dx<0||dx>1<<20||size<1||size>1024)return false;
            if(i>pos&&span+dx>room*64){
                if(last>pos){i=last;span=cut_width;h=cut_h;}
                break;
            }
            span+=dx;h=max(h,size);i=p-d->text;
            if(c==' '||c=='\t'||c=='-'){last=i;cut_width=span;cut_h=h;}
        }
        if(!h)m->advance(m->context,' ',d->run[pos],mode,&h);
        if(h<1||h>1024)return false;
        bool final=i>=d->length||d->text[i]=='\n';
        next=i+(final||d->text[i]=='\v');
        int lead=paragraph&&cls?h/3:0;
        bool forced=paragraph&&(mode&P_BREAK);
        int keep=paragraph&&(cls==P_HEAD||cls==P_SUBHEAD||cls==P_TITLE)?h:0;
        if(y>m->top&&(forced||y+lead+h+keep>m->height-m->bottom)){page++;y=m->top;}
        if(y>m->top)y+=lead;
        int width=(span+32)>>6;
        int extra=max(0,room-width);
        int off=mode&P_RIGHT?extra:mode&P_CENTER?extra/2:0;
        RichLine *line=layout->lines+layout->count++;
        *line=(RichLine){.first=pos,.end=i,.width=width,.x=m->margin+indent+off,
            .top=y+page*(m->height+m->gap),.height=h,.page=page,.begin=paragraph,.number=number};
        pos=next;
        y+=h+(final?(cls?h/3:h/5):0);
        paragraph=final;
    }
    layout->pages=page+1;return true;
}
int rich_line_at(const RichLayout *layout,int pos){
    int l=0,r=layout->count;
    while(l+1<r){
        int mid=(l+r)/2;
        if(layout->lines[mid].first>pos)r=mid;else l=mid;
    }
    return l;
}
int rich_y_at(const RichLayout *layout,int y){
    int l=0,r=layout->count;
    while(l+1<r){
        int mid=(l+r)/2;
        if(layout->lines[mid].top>y)r=mid;else l=mid;
    }
    if(l+1<layout->count){
        const RichLine *line=layout->lines+l;
        if(y-line->top-line->height>line[1].top-y)l++;
    }
    return l;
}
