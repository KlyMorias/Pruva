#include "write.h"

static const char *const styles[]={"Gövde","Başlık","Bölüm başlığı","Alt başlık","Alıntı"};
enum {PAGE_GAP=20,HEADER=96,FOOTER=36};
static struct {
    RichLayout layout;
    RichMetrics metric;
    Rect area,style,size,color,extra;
    int scroll,x,limit,zoom,menu,desired;
    u64 last_click,blink;
    int previous;
    bool caret;
    struct {
        bool open,replace,all;
        char value[2][128];
        int active,cursor;
        Search match;
    } find;
} ed;

void write_view_reset(void){
    RichLayout layout=ed.layout;
    ed=(typeof(ed)){.layout=layout,.zoom=100,.desired=-1,.caret=true};
    ed.layout.count=0;
    prose.track=prose.reflow=dirty=true;
}
void write_view_close(void){
    if(ed.layout.lines)page_release(ed.layout.lines);
    memset(&ed,0,sizeof ed);
}
void write_view_tick(void){
    if(foreground()!=APP_WRITER||ed.find.open||ed.menu||popup||modal_open||ed.layout.count==0)return;
    if(now>=ed.blink){
        ed.blink=now+585;ed.caret=!ed.caret;
        if(draft()->anchor==draft()->caret)dirty=true;
    }
}
static void visible(void){ed.blink=now+635;ed.caret=true;dirty=true;}
static int font_for(int run,int mode){
    int n=(rich_points_for(run,mode)*ed.zoom*4+150)/300;
    if(run&R_CODE)return n<=14?CODE14:n==15?CODE15:CODE16;
    if(rich_bold(run,mode)){
        static const int small[]={B11,B12,B13,B14,B15,B16,B17,B18,B19,B20,B21,B22};
        if(n<=22)return small[max(0,n-11)];
        if(n<=25)return B24;
        if(n<=27)return B26;
        if(n<=29)return B28;
        if(n<=31)return B30;
        if(n<=33)return B32;
        if(n<=37)return B36;
        return n<=41?B40:H44;
    }
    if(n<=12)return M12;
    if(n<=18)return R13+(n-13);
    if(n<=21)return R20;
    return n<=25?R24:n<=29?B28:n<=33?B32:B36;
}
static int measure(void *ctx,u32 code,int run,int mode,int *h){
    (void)ctx;
    int f=font_for(run,mode);
    *h=font_size(f)*3/2+2;
    return code=='\t'?4*glyph_step(f,' '):glyph_step(f,code);
}
static int stride(void){return ed.metric.height+PAGE_GAP;}
static int width_at(const RichLine *line,int offset){
    RichText *d=article();int n=0,h;
    for(int i=line->first;i<min(line->end,offset);){
        const char *p=d->text+i;u32 c=utf8_next(&p);
        n+=measure(NULL,c,d->run[i],d->para[i],&h);i=p-d->text;
    }
    return (n+32)>>6;
}
static int position_at(const RichLine *line,int x){
    RichText *d=article();
    int offset=(x-line->x)*64,width=0,h;
    for(int i=line->first;i<line->end;){
        const char *p=d->text+i;
        int dx=measure(NULL,utf8_next(&p),d->run[i],d->para[i],&h);
        if(offset<width+dx/2)return i;
        width+=dx;i=p-d->text;
    }
    return line->end;
}
static void recenter(void){
    if(!ed.layout.count||ed.area.h<1)return;
    const RichLine *line=ed.layout.lines+rich_line_at(&ed.layout,draft()->caret);
    ed.scroll=clamp(ed.scroll,line->top+line->height+20-ed.area.h,line->top-20);
    ed.scroll=clamp(ed.scroll,0,ed.limit);
}
static bool arrange(Rect r){
    Rect area=box(r.x+1,r.y+HEADER,r.w-2,r.h-HEADER-FOOTER);
    if(ed.find.open){area.y+=50;area.h-=50;}
    if(ed.area.w!=area.w||ed.area.h!=area.h)prose.reflow=prose.track=true;
    ed.area=area;
    if(prose.reflow||!ed.layout.count){
        int page_w=min(736,area.w-54),margin=clamp(page_w/11,42,65);
        ed.metric=(RichMetrics){page_w,page_w*1414/1000,margin,margin,margin,PAGE_GAP,32,measure,NULL};
        int total=article()->length+1;
        if(ed.layout.capacity<total){
            int cap=min(RICH_CAP,max(1024,total+total/3));
            RichLine *rows=page_acquire(cap*sizeof(RichLine));
            if(!rows){
                ed.layout.count=0;return false;
            }
            if(ed.layout.lines)page_release(ed.layout.lines);
            ed.layout=(RichLayout){.lines=rows,.capacity=cap};
        }
        if(!rich_flow(&ed.layout,article(),&ed.metric))return false;
        ed.limit=max(0,ed.layout.pages*stride()-area.h+20);
        prose.reflow=false;
    }
    ed.x=cx(area)-ed.metric.width/2;
    if(prose.track){recenter();prose.track=false;visible();}
    ed.scroll=clamp(ed.scroll,0,ed.limit);
    return ed.layout.count>0;
}
static void paint_line(int index,int current,int y){
    RichText *d=article();
    RichLine *line=ed.layout.lines+index;
    int a=begin_selection(),b=end_selection();
    int left=ed.x+line->x,mid=y+line->height/2;
    int mode=d->para[line->first];
    Color ink=0x182536;
    if((mode&P_STYLE)==P_QUOTE){
        ink=0x425875;fill(box(left-17,y,3,line->height),0x5c88b1,238);
    }
    if(line->begin&&(mode&P_LIST)){
        char marker[20];if(line->number)FMT(marker,"%d.",line->number);else COPY(marker,"•");
        endtext(left-12,mid,B15,0x305585,marker);
    }
    if(line->end>=a&&line->first<b&&a!=b){
        int start=width_at(line,max(line->first,a)),end=width_at(line,min(line->end,b));
        if(line->end<b&&line->end<d->length)end+=6;
        fill(box(left+start,y,max(1,end-start),line->height),ed.find.open?0xffe598:0xb5d6fd,255);
    }
    int x=0;
    for(int pos=line->first;pos<line->end;){
        int run=d->run[pos],font=font_for(run,mode);
        if(d->text[pos]=='\t'){x+=glyph_step(font,' ')*4;pos++;continue;}
        int start=pos,off=(x+32)>>6;
        while(pos<line->end&&d->run[pos]==run&&d->text[pos]!='\t'){
            const char *s=d->text+pos;
            x+=glyph_step(font,utf8_next(&s));
            pos=s-d->text;
        }
        int w=((x+32)>>6)-off,h=font_size(font);
        Color fg=run&R_FG?rich_palette[rich_color(run)]:ink;
        if(run&R_MARK)fill(box(left+off,mid-h*2/3,w,h*4/3),0xffeb67,160);
        text_run(left+off,mid,font,fg,d->text+start,pos-start,rich_italic(run,mode));
        if(run&R_UNDERLINE)fill(box(left+off,mid+h/2+1,w,1),fg,230);
        if(run&R_STRIKE)fill(box(left+off,mid,w,1),fg,220);
    }
    if(index==current&&a==b&&ed.caret&&!ed.find.open&&foreground()==APP_WRITER&&!modal_open&&!ed.menu){
        int h=font_size(font_for(draft()->style,mode))+6;
        fill(box(left+width_at(line,a),mid-h/2,2,h),th.accent,255);
    }
}
static void pages(Rect r){
    Rect before=clip;clip=intersect(clip,r);
    fill(r,th.dark?0x12171f:0xe4e9f0,255);hit(r,W_PAGE,0);
    int base=r.y+20-ed.scroll,current=rich_line_at(&ed.layout,draft()->caret);
    int width=ed.metric.width,height=ed.metric.height;
    int first=max(0,ed.scroll/stride()-1);
    for(int page=first;page<ed.layout.pages;page++){
        int y=base+page*stride();
        if(y>bottom(r))break;
        if(y+height<r.y)continue;
        Rect paper=box(ed.x,y,width,height);
        shadow(paper,3,6,28);rounded(paper,3,WHITE,255);
        border(paper,3,0x6d8096,50);
        char number[16];FMT(number,"%d",page+1);
        center(cx(paper),bottom(paper)-ed.metric.margin/2,M12,0x76839b,number);
    }
    int start=rich_y_at(&ed.layout,ed.scroll-20);
    for(int i=max(0,start-1);i<ed.layout.count;i++){
        RichLine *line=ed.layout.lines+i;int y=base+line->top;
        if(y>=bottom(r))break;
        if(y+line->height<r.y)continue;
        paint_line(i,current,y);
    }
    if(!article()->length&&!prose.import.phase&&draft()->caret==0&&article()->para[0]==0)
        text(ed.x+ed.metric.margin+7,base+ed.metric.top+12,R15,0x939faf,"Yazmaya başla…");
    if(ed.limit>0){
        Rect track=box(right(r)-17,r.y+7,14,r.h-14);
        int h=max(24,(int)((i64)track.h*r.h/(r.h+ed.limit)));
        int y=track.y+(int)((i64)(track.h-h)*ed.scroll/ed.limit);
        rounded(box(track.x+4,y,6,h),3,th.faint,is_hot(W_SCROLL,h)?210:142);
        hit(track,W_SCROLL,h);
    }
    clip=before;
}

static const int inline_format[]={R_BOLD,R_ITALIC,R_UNDERLINE,R_STRIKE,R_MARK,R_CODE};
static const int marks[]={S_BOLD,S_ITALIC,S_UNDERLINE,S_STRIKE,S_MARKER,S_MONO};
static const char *const tips[]={"Kalın   Ctrl + B","Eğik   Ctrl + I","Altı çizili   Ctrl + U",
    "Üstü çizili","Vurgula","Eş aralıklı"};
static const int align_marks[]={S_ALIGNLEFT,S_ALIGNCENTER,S_ALIGNRIGHT};
static const char *const align_tip[]={"Sola hizala","Ortala","Sağa hizala"};
static void dropdown(Rect r,int action,const char *label){
    liquid_control(r,12,is_hot(action,0)||ed.menu==action);
    trunc_text(r.x+12,cy(r),r.w-35,B13,th.ink,label);
    symbol(S_DOWN,right(r)-23,cy(r)-7,14,th.subtle);
    hit(r,action,0);
}
static void toolbar(Rect r){
    Draft *d=draft();
    int style=d->style,mode=d->content.para[begin_selection()];
    int x=r.x+13,end=right(r)-13,y=r.y+8;
    tool(box(x,y,34,34),W_NEW,0,S_PLUS,"Yeni belge   Ctrl + N",false);
    tool(box(x+36,y,34,34),W_OPEN,0,S_FOLDER,"Belge aç   Ctrl + O",false);
    tool(box(x+72,y,34,34),W_UNDO,0,S_UNDO,"Geri al   Ctrl + Z",false);
    tool(box(x+108,y,34,34),W_REDO,0,S_REDO,"Yinele   Ctrl + Y",false);
    char title[116];FMT(title,"%s%s",prose.title[0]?prose.title:"Adsız belge",prose.pending?"   •":"");
    int w=min(tw(B15,title),r.w-426);
    trunc_text(cx(r)-w/2-18,y+17,w,B15,th.ink,title);
    tip(box(cx(r)-w/2-23,y,w+18,34),W_AS,0,"Farklı kaydet   Ctrl + Shift + S");
    tool(box(end-235,y,34,34),W_SEARCH,0,S_SEARCH,"Bul   Ctrl + F",ed.find.open);
    tool(box(end-199,y,34,34),W_PRINT,0,S_PAPER,"PDF oluştur   Ctrl + P",false);
    tool(box(end-163,y,34,34),W_SEND,0,S_ARROWS,"Dışa aktar   Ctrl + E",false);
    ed.extra=box(end-127,y,34,34);tool(ed.extra,W_MORE,0,S_MORE,"Belge seçenekleri",ed.menu==W_MORE);
    btn(box(end-87,y,87,34),W_SAVE,0,"Kaydet",0,true,false);
    y+=44;
    int width=r.w>785?152:112;
    ed.style=box(x,y,width,34);dropdown(ed.style,W_STYLE,styles[mode&P_STYLE]);
    x+=width+7;
    char pt[16];FMT(pt,"%d nk",rich_points_for(style,mode));
    ed.size=box(x,y,74,34);dropdown(ed.size,W_SIZE,pt);
    x+=84;
    int step=r.w>=758?36:31;
    for(int i=0;i<COUNT(marks);i++,x+=step)
        tool(box(x,y,step-1,34),W_FORMAT,inline_format[i],marks[i],tips[i],(style&inline_format[i])!=0);
    ed.color=box(x,y,38,34);
    if(ed.menu==W_TONE||is_hot(W_TONE,0))rounded(ed.color,14,th.selected,255);
    center(x+18,y+13,B17,th.ink,"A");
    rounded(box(x+8,y+24,20,4),2,rich_palette[rich_color(style)],255);
    tip(ed.color,W_TONE,0,"Yazı rengi");x+=46;
    fill(box(x,y+7,1,20),th.line,255);x+=7;
    for(int i=0;i<COUNT(align_marks);i++,x+=step)
        tool(box(x,y,step-1,34),W_JUSTIFY,i*8,align_marks[i],align_tip[i],(mode&P_ALIGN)==i*8);
    if(x+2*step<end){
        tool(box(x,y,step-1,34),W_LIST,P_BULLET,S_BULLET,"Madde işaretleri   Ctrl + Shift + 8",(mode&P_LIST)==P_BULLET);
        x+=step;
        tool(box(x,y,step-1,34),W_LIST,P_NUMBER,S_ORDERED,"Numaralandırma   Ctrl + Shift + 7",(mode&P_LIST)==P_NUMBER);
        x+=step;
    }
    if(x+step<end)tool(box(x,y,step-1,34),W_CLEAN,0,S_ERASER,"Biçimi temizle",false);
    fill(box(r.x,r.y+HEADER-1,r.w,1),th.line,228);
}
static void foot(Rect r){
    int x=r.x+18,y=bottom(r)-FOOTER/2,end=right(r)-16;
    fill(box(r.x,y-FOOTER/2,r.w,1),th.line,220);
    char stats[100];
    int page=ed.layout.lines[rich_line_at(&ed.layout,draft()->caret)].page+1;
    if(begin_selection()==end_selection())FMT(stats,"Sayfa %d / %d     ·     %d sözcük     ·     %d karakter",page,ed.layout.pages,ed.layout.words,ed.layout.characters);
    else FMT(stats,"Sayfa %d / %d     ·     Seçim etkin",page,ed.layout.pages);
    trunc_text(x,y,min(338,r.w-334),M12,th.subtle,stats);
    int tx=x+min(350,r.w-315);
    const char *status=prose.pending?"Düzenleniyor":prose.original>=0?office_warning(prose.flags):
                    write_attached()?volume?"Kaydedildi":"Bellekte":"Yeni belge";
    trunc_text(tx,y,end-tx-131,M12,prose.flags?th.bad:th.subtle,status);
    if(prose.original>=0)tip(box(tx,y-14,end-tx-131,28),W_INFO,0,status);
    char zoom[20];FMT(zoom,"%d%%",ed.zoom);
    tool(box(end-106,y-14,28,28),W_ZOOM,-1,S_MINIMIZE,"Küçült",false);
    center(end-53,y,B12,th.ink,zoom);
    tip(box(end-76,y-14,46,28),W_ZOOM,0,"Normal boyut");
    tool(box(end-28,y-14,28,28),W_ZOOM,1,S_PLUS,"Büyüt",false);
}
static void menu_item(Rect b,int action,int index,const char *caption,int icon,bool on){
    if(on||is_hot(action,index))rounded(b,10,on?th.selected:th.hover,255);
    if(icon)symbol(icon,b.x+9,cy(b)-9,18,th.ink);
    trunc_text(b.x+(icon?37:14),cy(b),b.w-(icon?65:42),B13,th.ink,caption);
    if(on)symbol(S_CHECK,right(b)-24,cy(b)-8,16,th.dark?th.ink:th.accent);
    hit(b,action,index);
}
static void menus(Rect r){
    hit(r,W_CLOSE,0);
    int choice=ed.menu;
    int style=draft()->style,mode=article()->para[begin_selection()];
    if(choice==W_TONE){
        Rect p=box(ed.color.x-111,bottom(ed.color)+4,260,111);
        panel(p,19,true);
        for(int i=0;i<RICH_COLORS;i++){
            int x=p.x+34+i%5*48,y=p.y+34+i/5*43;
            circle(x,y,14,rich_palette[i],255);
            border(box(x-14,y-14,28,28),14,WHITE,106);
            if(rich_color(style)==i||is_hot(W_RUN,i))border(box(x-18,y-18,36,36),18,th.ink,245);
            hit(box(x-19,y-19,38,38),W_RUN,i);
        }
    }else if(choice==W_MORE){
        static const int acts[]={W_AS,W_FIND_REPLACE,W_BREAK,W_LIST,W_LIST,W_CLEAN,W_INFO};
        static const int syms[]={S_SAVE,S_SEARCH,S_BREAK,S_BULLET,S_ORDERED,S_ERASER,S_INFO};
        static const char *const captions[]={"Farklı kaydet…","Bul ve değiştir…","Sayfa sonu ekle","Madde işaretleri","Numaralı liste","Biçimi temizle","Belge bilgileri"};
        int h=min(36,(r.h-65)/COUNT(acts));
        Rect p=box(right(r)-264,r.y+46,243,COUNT(acts)*h+16);
        panel(p,18,true);
        for(int i=0;i<COUNT(acts);i++)menu_item(box(p.x+8,p.y+8+i*h,p.w-16,h),acts[i],i==3?P_BULLET:i==4?P_NUMBER:0,captions[i],syms[i],false);
    }else{
        bool size=choice==W_SIZE;
        int count=size?RICH_SIZES:COUNT(styles);
        int h=min(36,(r.h-111)/count);
        Rect p=box(size?ed.size.x:ed.style.x,r.y+91,size?139:196,count*h+14);
        panel(p,17,true);
        for(int i=0;i<count;i++){
            char name[32];if(size)FMT(name,"%d nk",rich_points[i]);
            menu_item(box(p.x+7,p.y+7+i*h,p.w-14,h),W_RUN,i,
                size?(i?name:"Otomatik"):styles[i],0,(size?rich_size(style):mode&P_STYLE)==i);
        }
    }
}
static void select_find_field(int which){
    ed.find.cursor=strlen(ed.find.value[which]);ed.find.active=which;ed.find.all=true;dirty=true;
}
static void locate(int origin,bool backwards){
    ed.find.match=text_search(article()->text,ed.find.value[0],false,origin,backwards);
    if(ed.find.match.count){
        Match found=ed.find.match.selected;
        draft()->anchor=found.start;write_position(found.end,true);
    }
    dirty=true;
}
static void find_change(void){
    Match found=ed.find.match.selected;
    if(!ed.find.match.count)return;
    if(found.start==begin_selection()&&found.end==end_selection()){
        write_edit(ed.find.value[1],false,false);
        locate(draft()->caret,false);
    }else locate(begin_selection(),false);
}
static void find_open(bool replace){
    int a=begin_selection(),b=end_selection();
    if(!ed.find.open&&a<b&&b-a<(int)sizeof ed.find.value[0]&&rich_end(article(),a)>=b){
        memcpy(ed.find.value[0],article()->text+a,b-a);ed.find.value[0][b-a]=0;
    }
    ed.find.open=true;ed.find.replace=replace;
    select_find_field(0);locate(a,false);
}
static void find_input(Event e){
    if(e.key==KEY_ESC){ed.find.open=false;prose.track=dirty=true;return;}
    if(e.key==KEY_TAB&&ed.find.replace){select_find_field(1-ed.find.active);return;}
    if(e.key==KEY_F3||e.key==KEY_ENTER){
        if(ed.find.active&&e.key==KEY_ENTER)find_change();
        else locate(e.mods&MOD_SHIFT?begin_selection():end_selection(),e.mods&MOD_SHIFT);
        return;
    }
    if(e.mods&MOD_CTRL){
        if(e.key==KEY_F||e.key==KEY_H){find_open(e.key==KEY_H);return;}
    }
    int active=ed.find.active;
    if(edit_line(e,ed.find.value[active],sizeof ed.find.value[active],&ed.find.cursor,&ed.find.all)){
        if(!active)locate(0,false);
        dirty=true;
    }
}
static void find_draw(Rect r){
    int x=r.x+17,y=r.y+HEADER+5,end=right(r)-16;
    int w=ed.find.replace?(r.w-309)/2:r.w-297;
    int count=ed.find.replace?2:1;
    for(int i=0;i<count;i++){
        Rect f=box(x,y,ed.find.replace?w:r.w-249,37);
        rounded(f,14,th.field,255);border(f,14,i==ed.find.active?th.accent:th.line,255);
        hit(f,W_FIELD,i);
        const char *s=ed.find.value[i];int offset=x+12;
        Rect before=clip;clip=intersect(clip,inset(f,7));
        if(!*s)text(offset,cy(f),M14,th.faint,i?"Yeni metin":"Belgede ara");
        if(i==ed.find.active){
            int a=twn(M14,s,ed.find.cursor);offset-=max(0,a-f.w+26);
            if(ed.find.all)fill(box(offset,f.y+8,tw(M14,s),22),th.accent,48);
            fill(box(offset+a,f.y+9,2,19),th.accent,216);
        }
        text(offset,cy(f),M14,th.ink,s);
        clip=before;x+=f.w+7;
    }
    char stats[36];FMT(stats,"%d / %d",ed.find.match.index,ed.find.match.count);
    int right_=end-(ed.find.replace?89:0);
    if(ed.find.replace)btn(box(end-84,y,84,36),W_REPLACE,0,"Değiştir",0,true,!ed.find.match.count);
    endtext(right_-119,y+18,M13,th.subtle,stats);
    tool(box(right_-106,y+1,34,34),W_PREV,0,S_UP,"Önceki",false);
    tool(box(right_-71,y+1,34,34),W_NEXT,0,S_DOWN,"Sonraki",false);
    tool(box(right_-35,y+1,34,34),W_CLOSE,0,S_CLOSE,"Aramayı kapat",false);
}
static void info(Rect r){
    fill(r,0x0c192f,95);hit(r,W_CLOSE,0);
    Rect b=box(cx(r)-225,cy(r)-134,450,268);
    panel(b,24,true);int x=b.x+24,y=b.y+35;
    app_icon(I_WRITER,x,y-18,39);
    trunc_text(x+52,y,302,B19,th.ink,*prose.title?prose.title:"Adsız belge");
    tool(box(right(b)-51,y-16,32,32),W_CLOSE,0,S_CLOSE,"Kapat",false);
    char stats[108];FMT(stats,"%d sayfa     ·     %d sözcük     ·     %d karakter",ed.layout.pages,ed.layout.words,ed.layout.characters);
    text(x,y+48,M14,th.subtle,stats);
    fill(box(x,y+74,b.w-48,1),th.line,227);
    text(x,y+104,B15,th.ink,prose.original>=0?"Özgün dosya korunuyor":write_attached()?"Pruva belgesi":"Yeni belge");
    const char *description=prose.flags?office_warning(prose.flags):
        prose.original>=0?"Metin ve temel biçimler içe aktarıldı. Düzenlediğinde bir kopya kaydedilir.":
        "Farklı kaydet seçeneğiyle DOCX veya ODT biçiminde yeni bir kopya oluşturabilirsin.";
    paragraph(x,y+133,b.w-48,M14,th.subtle,22,description);
    btn(box(right(b)-192,bottom(b)-59,168,39),W_AS,0,"Farklı kaydet",S_SAVE,true,false);
}
static void loading(Rect r){
    bool fail=prose.import.phase==JOB_FAILED;
    hit(r,ACTION_BODY,0);fill(r,0x0c192f,90);
    Rect b=box(cx(r)-222,cy(r)-103,444,206);
    panel(b,23,true);int x=b.x+23,y=b.y+37;
    app_icon(I_WRITER,x,y-19,38);
    text(x+51,y,B19,th.ink,fail?"Belge açılamadı":"Belge açılıyor");
    paragraph(x,y+50,b.w-46,M15,th.subtle,23,fail?office_error(prose.import.error):"Metin ve paragraf stilleri okunuyor.");
    btn(box(right(b)-140,bottom(b)-58,117,37),W_CANCEL,0,fail?"Kapat":"Vazgeç",0,false,false);
}
void writer_draw(Rect r){
    if(!draft()){center(cx(r),cy(r),B15,th.ink,"Bellek yetersiz. Bir pencere kapatıp yeniden aç.");return;}
    toolbar(r);
    if(arrange(r)){
        pages(ed.area);foot(r);
        if(ed.find.open)find_draw(r);
    }else center(cx(r),cy(r),B15,th.ink,"Sayfa düzeni için yeterli bellek yok.");
    if(ed.menu==W_INFO)info(r);
    else if(ed.menu)menus(r);
    if(prose.import.phase)loading(r);
}
static void zoom(int step){
    ed.zoom=step?clamp(ed.zoom+step*10,80,140):100;
    prose.reflow=prose.track=dirty=true;
}
static void action(int a,int index){
    int menu=ed.menu;ed.menu=0;visible();ed.desired=-1;
    if(a==W_CLOSE){if(!menu)ed.find.open=false;return;}
    if(a==W_FIELD){select_find_field(index);return;}
    if(a==W_REPLACE){find_change();return;}
    if(a==W_NEXT||a==W_PREV){
        locate(a==W_PREV?begin_selection():end_selection(),a==W_PREV);return;
    }
    if(a==W_SEARCH||a==W_FIND_REPLACE){find_open(a==W_FIND_REPLACE);return;}
    ed.find.open=false;
    if(a==W_STYLE||a==W_SIZE||a==W_TONE||a==W_MORE||a==W_INFO){ed.menu=a;return;}
    int style=article()->para[begin_selection()];
    switch(a){
        case W_RUN:
            if(menu==W_STYLE)write_align(P_STYLE,index);
            else if(menu==W_SIZE)write_format(R_SIZE,index<<10);
            else if(menu==W_TONE)write_format(R_FG,index<<6);
            break;
        case W_FORMAT:write_format(index,-1);break;
        case W_JUSTIFY:write_align(P_ALIGN,index);break;
        case W_LIST:write_align(P_LIST,(style&P_LIST)==index?0:index);break;
        case W_CLEAN:write_format(R_FLAGS,0);break;
        case W_BREAK:write_edit("\n",false,true);break;
        case W_ZOOM:zoom(index);break;
        default:write_file(a);break;
    }
}
static void vertical(int dir,bool shift){
    int index=rich_line_at(&ed.layout,draft()->caret);
    RichLine *line=ed.layout.lines+index;
    if(ed.desired<0)ed.desired=line->x+width_at(line,draft()->caret);
    if(abs_i(dir)>1)index=rich_y_at(&ed.layout,line->top+(dir<0?-1:1)*max(1,ed.area.h-38));
    else index=clamp(index+dir,0,ed.layout.count-1);
    write_position(position_at(ed.layout.lines+index,ed.desired),shift);
}
static void keyboard(Event e){
    bool shift=e.mods&MOD_SHIFT,ctrl=e.mods&MOD_CTRL;
    int k=e.key;
    visible();
    if(ed.menu){
        if(k==KEY_ESC){ed.menu=0;return;}
        if(!ctrl)return;
        ed.menu=0;
    }
    if(ed.find.open){find_input(e);return;}
    RichText *d=article();Draft *v=draft();
    int pos=v->caret,a=begin_selection(),b=end_selection();
    if(ctrl){
        if(k>=KEY_1&&k<=KEY_4){
            write_align(P_STYLE,k-KEY_1+1);return;
        }
        if(shift&&(k==KEY_7||k==KEY_8)){action(W_LIST,k==KEY_7?P_NUMBER:P_BULLET);return;}
        switch(k){
            case KEY_A:v->anchor=0;write_position(d->length,true);return;
            case KEY_C:case KEY_X:write_copy(k==KEY_X);return;
            case KEY_V:write_edit(clipboard,false,false);return;
            case KEY_B:write_format(R_BOLD,-1);return;
            case KEY_I:write_format(R_ITALIC,-1);return;
            case KEY_U:write_format(R_UNDERLINE,-1);return;
            case KEY_L:write_align(P_ALIGN,0);return;
            case KEY_R:write_align(P_ALIGN,P_RIGHT);return;
            case KEY_J:write_align(P_ALIGN,P_CENTER);return;
            case KEY_0:if(shift)zoom(0);else write_align(P_STYLE,P_BODY);return;
            case KEY_EQUAL:case KEY_MINUS:zoom(k==KEY_EQUAL?1:-1);return;
            case KEY_F:case KEY_H:find_open(k==KEY_H);return;
            case KEY_N:write_file(W_NEW);return;
            case KEY_O:write_file(W_OPEN);return;
            case KEY_S:write_file(shift?W_AS:W_SAVE);return;
            case KEY_E:write_file(W_SEND);return;
            case KEY_P:write_file(W_PRINT);return;
            case KEY_Z:case KEY_Y:write_file(shift||k==KEY_Y?W_REDO:W_UNDO);return;
        }
    }
    if(k==KEY_F3){
        if(*ed.find.value[0])locate(shift?a:b,shift);else find_open(false);
        return;
    }
    if((k==KEY_UP||k==KEY_DOWN||k==KEY_PGUP||k==KEY_PGDN)&&ed.layout.count&&!prose.reflow){
        vertical(k==KEY_UP?-1:k==KEY_DOWN?1:k==KEY_PGUP?-2:2,shift);return;
    }
    ed.desired=-1;
    if(k==KEY_LEFT||k==KEY_RIGHT){
        int n=k==KEY_LEFT?ctrl?word_left(d->text,pos):prev_char(d->text,pos):
                ctrl?word_right(d->text,pos):next_char(d->text,pos);
        if(!shift&&!ctrl&&a!=b)n=k==KEY_LEFT?a:b;
        write_position(n,shift);return;
    }
    if(k==KEY_HOME||k==KEY_END){
        int target=k==KEY_HOME?0:d->length;
        if(!ctrl&&ed.layout.count&&!prose.reflow){
            RichLine *line=ed.layout.lines+rich_line_at(&ed.layout,pos);
            target=k==KEY_HOME?line->first:line->end;
            if(k==KEY_END&&target<d->length&&d->text[target]!='\n'&&d->text[target]!='\v')
                target=prev_char(d->text,target);
        }
        write_position(target,shift);return;
    }
    if(k==KEY_DELETE||k==KEY_BACKSPACE){
        if(a==b){
            if(k==KEY_DELETE)v->anchor=ctrl?word_right(d->text,pos):next_char(d->text,pos);
            else if((d->para[a]&P_LIST)&&a==rich_start(d,a)){write_align(P_LIST,0);return;}
            else v->anchor=ctrl?word_left(d->text,pos):prev_char(d->text,pos);
        }
        write_edit("",false,false);return;
    }
    if(k==KEY_ENTER){
        if(!ctrl&&!shift&&a==b&&(d->para[a]&P_LIST)&&a==rich_start(d,a)&&a==rich_end(d,a)){
            write_align(P_LIST,0);return;
        }
        write_edit(shift&&!ctrl?"\v":"\n",false,ctrl);return;
    }
    if(k==KEY_TAB&&!ctrl){write_edit("\t",false,false);return;}
    if(e.ch>=32&&!(e.mods&(MOD_META|MOD_CTRL|MOD_ALT))){
        char s[8]={0};utf8_write(s,e.ch);
        write_edit(s,true,false);
    }
}
static void pointer(Event e,Hit h){
    if(!ed.layout.count||prose.reflow)return;
    int y=e.y-ed.area.y;
    if(h.action==W_SCROLL){
        int track=max(1,h.r.h-h.index);
        ed.scroll=clamp((int)((i64)(e.y-h.r.y-h.index/2)*ed.limit/track),0,ed.limit);
        prose.track=false;dirty=true;return;
    }
    if(h.action!=W_PAGE)return;
    if(ed.find.open)ed.find.open=false;
    int idx=rich_y_at(&ed.layout,ed.scroll-20+y);
    int pos=position_at(ed.layout.lines+idx,e.x-ed.x);
    bool twice=e.type==EV_PRESS&&ed.last_click&&now-ed.last_click<396&&pos==ed.previous;
    if(e.type==EV_PRESS){
        ed.last_click=twice?0:now;ed.previous=pos;
    }else if(pos!=ed.previous)ed.last_click=0;
    if(twice){
        const char *s=article()->text;
        if(pos<article()->length&&s[pos]!='\n')pos=next_char(s,pos);
        draft()->anchor=word_left(s,pos);
        write_position(word_right(s,draft()->anchor),true);
    }else write_position(pos,e.type==EV_MOVE||(e.mods&MOD_SHIFT));
    ed.desired=-1;visible();
}
void writer_event(Event e,Hit h){
    if(!draft())return;
    if(prose.import.phase){
        if((e.type==EV_RELEASE&&e.button==1&&h.action==W_CANCEL)||
           (e.type==EV_KEY&&(e.key==KEY_ESC||(e.key==KEY_ENTER&&prose.import.phase==JOB_FAILED))))
            office_close(&prose.import);
        return;
    }
    if(e.type==EV_KEY){keyboard(e);return;}
    if(e.type==EV_SCROLL&&!ed.menu){
        if(e.mods&MOD_CTRL)zoom(e.scroll>0?-1:1);
        else{ed.scroll=clamp(ed.scroll+e.scroll*71,0,ed.limit);prose.track=false;dirty=true;}
        return;
    }
    if(!ed.menu&&((e.type==EV_PRESS&&e.button==1)||e.type==EV_MOVE)){
        pointer(e,h);return;
    }
    if(e.type==EV_RELEASE&&e.button==1&&h.action>0&&h.action!=W_PAGE&&h.action!=W_SCROLL)
        action(h.action,h.index);
}
