/* Sayfa, a local PDF reader. Formatting and font parsing happen in a
 * separate user task. This window only consumes completed, checked pages. */
#include "apps.h"
#include "picker.h"
#include "document.h"
enum { SHELF,LOADING,VIEWING,ERROR };
enum { OPEN=1,IMPORT,BACK,ROTATE,LESS,MORE,FIT,WIDTH,PREV,NEXT,GOTO,FIND,COPY_TEXT,SHARE,
       SELECT,VERTICAL,HORIZONTAL,PREV_MATCH,NEXT_MATCH,CANCEL_FIND,ABOUT };
static Document file;
static struct {
    int mode,number,angle,zoom,x,y;
    int selected,top,rows,selection_a,selection_b;
    int hits,current;
    char term[96],error[154];
    int match_a,match_b;
    u64 refresh,resize_at;
    bool changed,fit;
    Rect page,view;
} r;
static int list[FS_MAX];
static int titles(void){
    int n=1;list[0]=0;
    for(int i=FS_FIRST;i<FS_MAX;i++)if(document_item(i))list[n++]=i;
    r.selected=clamp(r.selected,0,n-1);return n;
}
static const char *label(int id){
    return !id?"Pruva  ·  İlk adımlar":node(id)?node(id)->name:"PDF belgesi";
}
static void clear_selection(void){
    r.selection_a=r.selection_b=r.match_a=r.match_b=-1;
    r.hits=r.current=0;
}
void reader_close(void){
    document_close(&file);memset(&r,0,sizeof r);
}
static void shelf(void){
    int item=file.id;
    reader_close();
    int n=titles();for(int i=0;i<n;i++)if(list[i]==item)r.selected=i;
    r.rows=1;r.top=r.selected;dirty=true;
}
static void error(int code){
    const char *reason;
    switch(code){
        case PAPER_LOCKED:reason="Parolalı PDF dosyaları bu sürümde açılamıyor.";break;
        case PAPER_MEMORY:reason="Bu sayfayı açmak için yeterli bellek yok.";break;
        case PAPER_LIMIT:reason="Belge boyutu veya sayfa karmaşıklığı sınırı aşıldı.";break;
        case DOCUMENT_CHANGE:reason="Dosya taşındı, değişti veya artık okunamıyor.";break;
        case DOCUMENT_TASK:reason="Belge işlemi durduruldu. Diğer uygulamalarını kullanabilirsin.";break;
        case PAPER_UNSUPPORTED:reason="Sayfanın veri biçimi desteklenmiyor.";break;
        default:reason="Dosya eksik veya PDF yapısı geçersiz.";break;
    }
    document_close(&file);COPY(r.error,reason);r.mode=ERROR;dirty=true;
    logf_("Paper: error=%d\n",code);
}
void reader_begin(int arg){
    reader_close();r.rows=1;
    if(arg<0)return;
    int status=document_open(&file,arg);
    if(status<0){error(status);return;}
    r.mode=LOADING;r.fit=!arg;clear_selection();dirty=true;
}
static Rect viewport(void){
    Rect q=content(APP_PAPER);
    return box(q.x+1,q.y+55,q.w-2,q.h-105);
}
static void scroll_limit(void){
    r.x=clamp(r.x,0,max(0,r.page.w+46-r.view.w));
    r.y=clamp(r.y,0,max(0,r.page.h+42-r.view.h));
}
static void scale(int *width,int *height){
    Rect box=viewport();
    int w=file.size[r.number][(r.angle/90)&1],h=file.size[r.number][1-(r.angle/90&1)];
    double z=r.zoom?r.zoom*.01:(box.w-46.)/w;
    if(!r.zoom&&r.fit&&h*z>box.h-42.)z=(box.h-42.)/h;
    if(w*z>PAPER_MAX_SIDE)z=(double)PAPER_MAX_SIDE/w;
    if(h*z>PAPER_MAX_SIDE)z=(double)PAPER_MAX_SIDE/h;
    if(w*h*z*z>PAPER_PIXELS)z=(double)rootf((float)PAPER_PIXELS/(w*h));
    *width=max(1,(int)(w*z));*height=max(1,(int)(h*z));
    while(*width**height>PAPER_PIXELS)(*height)--;
}
static void render(void){
    int w,h;scale(&w,&h);
    int code=document_page(&file,r.number,w,h,r.angle);
    if(code<0){error(code);return;}
    clear_selection();r.changed=false;r.mode=LOADING;dirty=true;
}
static void change(int n){
    if(!file.pages)return;
    r.number=clamp(n,0,file.pages-1);r.x=r.y=0;r.changed=true;r.resize_at=0;
    clear_selection();r.term[0]=0;dirty=true;
}
static void find(bool reverse,bool reset);
void reader_tick(void){
    if(r.mode==SHELF||r.mode==ERROR)return;
    if(windows[APP_PAPER].hidden||windows[APP_PAPER].space!=active_space)return;
    int status=document_poll(&file);
    if(status<0){error(status);return;}
    if(status==DOCUMENT_INDEX){render();return;}
    if(status==DOCUMENT_PAGE){
        if(r.changed&&now>=r.resize_at){render();return;}
        if(r.mode==LOADING){
            r.mode=VIEWING;
            if(*r.term)find(false,true);
            dirty=true;
        }
    }
    if(r.mode==LOADING&&now>=r.refresh){dirty=true;r.refresh=now+200;}
}
static void library(Rect body){
    int n=titles(),x=body.x+24,w=body.w-48,y=body.y;
    text(x,y+36,B22,th.ink,"PDF belgeleri");
    text(x,y+61,M13,th.subtle,"Belgelerindeki PDF’ler ve Pruva kılavuzu");
    btn(box(right(body)-161,y+23,137,40),IMPORT,0,"İçe aktar",S_DOWNLOAD,false,false);
    int step=62;r.rows=max(1,(body.h-136)/step);
    r.top=clamp(r.top,0,max(0,n-r.rows));
    for(int i=r.top;i<min(n,r.top+r.rows);i++){
        int id=list[i];bool focus=r.selected==i;
        Rect row=box(x,y+88+(i-r.top)*step,w-(n>r.rows?12:0),56);
        if(focus||is_hot(OPEN,id))rounded(row,14,focus?th.selected:th.hover,255);
        else card(row,14);
        if(focus)border(row,14,th.accent,130);
        app_icon(id?I_PAPER:I_GUIDE,x+13,cy(row)-18,36);
        trunc_text(x+62,cy(row)-10,row.w-204,B15,th.ink,label(id));
        trunc_text(x+62,cy(row)+11,row.w-204,M13,th.subtle,id?node(node(id)->parent)->name:"Kullanım kılavuzu   ·   9 sayfa");
        char cap[40];size_t size=0;
        if(!id)user_manual(&size);else size=node(id)->len;
        fs_size(cap,sizeof cap,size);
        endtext(right(row)-56,cy(row),M13,th.subtle,cap);
        symbol(S_RIGHT,right(row)-36,cy(row)-9,18,th.subtle);
        hit(row,OPEN,id);
    }
    if(n>r.rows){
        int room=r.rows*step-6,t=max(20,room*r.rows/n);
        rounded(box(x+w-4,y+88+(room-t)*r.top/(n-r.rows),4,t),2,th.faint,212);
    }
    if(n==1&&body.h>355){
        int yy=cy(body)+57;
        symbol(S_PAPER,cx(body)-24,yy-57,48,th.faint);
        center(cx(body),yy+20,B17,th.ink,"Kendi PDF’ni oluştur");
        center(cx(body),yy+48,M14,th.subtle,"Notlar, Tablolar veya Galeri’de Ctrl + P tuşlarına bas.");
    }
    text(x,bottom(body)-24,M13,th.subtle,"Ctrl + O   Dosya aç      ·      Ctrl + Shift + O   İçe aktar      ·      En çok 8 MiB");
}
static void progress(Rect body){
    char s[70];int x=cx(body),y=cy(body);
    if(file.step==DOCUMENT_READ)FMT(s,"Dosya okunuyor   ·   %%%u",file.copied*100/file.job.bytes);
    else if(!file.pages)COPY(s,"Belge açılıyor…");
    else FMT(s,"%d. sayfa hazırlanıyor…",r.number+1);
    center(x,y+5,B17,th.ink,s);
    int pos=now/5%376;pos=pos>188?376-pos:pos;
    rounded(box(x-124,y+34,248,6),3,th.line,255);
    rounded(box(x-124+pos,y+34,60,6),3,th.accent,255);
}
static bool has_selection(void){return r.selection_a>=0&&r.selection_b>=0;}
static void highlight(int a,int b,Color shade){
    if(a<0||b<0||!file.page)return;
    for(int i=min(a,b);i<=max(a,b)&&i<(int)file.page->count;i++){
        const PaperLetter *q=file.page->text+i;
        fill(box(r.page.x+q->x,r.page.y+q->y,q->w,q->h),shade,105);
    }
}
static void canvas(void){
    Rect v=r.view=viewport();Rect old=clip;clip=intersect(old,v);
    fill(v,th.dark?0x12171f:0xdfe5eb,255);
    int w=file.page->width,h=file.page->height;
    r.page=box(0,0,w,h);scroll_limit();
    r.page.x=v.x+max(23,(v.w-w)/2)-r.x;
    r.page.y=v.y+max(21,(v.h-h)/2)-r.y;
    shadow(r.page,0,10,70);
    Rect q=intersect(r.page,clip);
    for(int y=q.y;q.w>0&&y<bottom(q);y++){
        const u32 *src=file.picture+(y-r.page.y)*w+q.x-r.page.x;
        memcpy(pixels+y*sw+q.x,src,q.w*4);
    }
    hit(r.page,SELECT,0);
    highlight(r.match_a,r.match_b,0xffad1e);
    highlight(r.selection_a,r.selection_b,0x2b95ed);
    if(h+42>v.h){
        int room=v.h-22,sz=max(32,room*v.h/(h+42));
        int y=v.y+11+(room-sz)*r.y/(h+42-v.h);
        rounded(box(right(v)-11,y,5,sz),2,th.faint,205);
        hit(box(right(v)-16,v.y+11,16,room),VERTICAL,sz);
    }
    if(w+46>v.w){
        int room=v.w-28,sz=max(32,room*v.w/(w+46));
        int x=v.x+14+(room-sz)*r.x/(w+46-v.w);
        rounded(box(x,bottom(v)-9,sz,5),2,th.faint,205);
        hit(box(v.x+14,bottom(v)-14,room,14),HORIZONTAL,sz);
    }
    clip=old;
}
void reader_draw(Rect body){
    if(r.mode==SHELF){library(body);return;}
    int x=body.x+17,y=body.y+27,end=right(body)-14;
    tool(box(x,y-17,34,34),BACK,0,S_LEFT,"Belgelere dön   ·   Esc",false);
    if(r.mode==ERROR){
        symbol(S_WARNING,cx(body)-23,cy(body)-81,46,th.bad);
        center(cx(body),cy(body)-5,B19,th.ink,"PDF açılamadı");
        center(cx(body),cy(body)+35,M14,th.subtle,r.error);
        btn(box(cx(body)-91,cy(body)+77,182,40),BACK,0,"Belgelere dön",S_LEFT,false,false);
        return;
    }
    trunc_text(x+42,y,body.w-(r.mode==VIEWING?403:106),B15,th.ink,label(file.id));
    if(r.mode==LOADING){progress(body);return;}
    int w,h;scale(&w,&h);
    if(!r.zoom&&(w!=(int)file.page->width||h!=(int)file.page->height)&&!r.changed){
        r.resize_at=now+190;r.changed=true;
    }
    int left=end-292;
    tool(box(left,y-17,34,34),FIND,0,S_SEARCH,"Sayfada bul   ·   Ctrl + F",!!*r.term);
    tool(box(left+38,y-17,34,34),ROTATE,0,S_RESTART,"Sağa döndür   ·   R",false);
    tool(box(left+78,y-17,34,34),LESS,0,S_MINIMIZE,"Uzaklaştır   ·   -",false);
    char str[64];int unit=file.size[r.number][(r.angle/90)&1];
    FMT(str,"%%%u",(file.page->width*100+unit/2)/unit);
    center(left+143,y,M13,th.ink,str);
    hit(box(left+111,y-17,62,34),WIDTH,0);
    tool(box(left+174,y-17,34,34),MORE,0,S_PLUS,"Yakınlaştır   ·   +",false);
    tool(box(left+215,y-17,34,34),FIT,0,S_MAXIMIZE,"Sayfaya veya genişliğe sığdır   ·   0",!r.zoom&&r.fit);
    tool(box(end-34,y-17,34,34),SHARE,0,file.id?S_ARROWS:S_SAVE,
         file.id?"Dışa aktar   ·   Ctrl + E":"Belgeler’e kopyala   ·   Ctrl + S",false);
    canvas();
    int by=bottom(body)-25;
    FMT(str,"%d  /  %d",r.number+1,file.pages);
    tool(box(cx(body)-103,by-16,32,32),PREV,0,S_LEFT,"Önceki sayfa   ·   ←",false);
    tool(box(cx(body)+71,by-16,32,32),NEXT,0,S_RIGHT,"Sonraki sayfa   ·   →",false);
    center(cx(body),by,B14,th.ink,str);
    tip(box(cx(body)-67,by-17,134,34),GOTO,0,"Sayfaya git   ·   Ctrl + G");
    if(*r.term){
        FMT(str,"%d / %d",r.current,r.hits);
        text(x+5,by,M13,th.ink,str);
        tool(box(x+86,by-15,30,30),PREV_MATCH,0,S_UP,"Önceki sonuç   ·   Shift + F3",false);
        tool(box(x+118,by-15,30,30),NEXT_MATCH,0,S_DOWN,"Sonraki sonuç   ·   F3",false);
        tool(box(x+150,by-15,30,30),CANCEL_FIND,0,S_CLOSE,"Aramayı kapat",false);
    }else if(file.page->omitted){
        symbol(S_WARNING,x+2,by-9,18,th.subtle);
        text(x+26,by,M13,th.subtle,file.page->omitted==OMIT_FONT?"Yedek yazı tipi":"Eksik öğeler var");
        tip(box(x,by-16,183,32),ABOUT,0,"Gösterim ayrıntıları");
    }else text(x+3,by,M13,th.subtle,"PDF   ·   Salt okunur");
    if(has_selection()){
        label_icon(box(end-131,by-16,131,32),S_COPY,B13,th.accent,"Kopyala");
        hit(box(end-131,by-16,131,32),COPY_TEXT,0);
    }else endtext(end-5,by,M13,th.subtle,"Ctrl + G   Sayfaya git");
}
/* Text is in PDF painting order. A gap between baselines marks a line
 * break. A large inline gap in consecutively positioned glyphs is a
 * word space in files which omit an explicit space glyph. */
static int separator(const PaperLetter *a,const PaperLetter *b){
    if(!a||!b)return 0;
    if(!r.angle){
        if(abs_i((int)b->y+b->h-a->y-a->h)>max(a->h,b->h)*2/3)return '\n';
        if(a->code!=' '&&b->code!=' '&&(int)b->x-a->x-a->w>max(2,(int)a->h/4))return ' ';
    }
    return 0;
}
static void copy_text(void){
    if(!file.page||!has_selection()){toast(S_INFO,"Önce metin seç.");return;}
    int first=min(r.selection_a,r.selection_b),end=max(r.selection_a,r.selection_b);
    int n=0;
    for(int i=first;i<=end&&i<(int)file.page->count;i++){
        if(n+6>=(int)sizeof clipboard){toast(S_INFO,"Seçimin ilk 32 KiB’ı kopyalandı.");break;}
        const PaperLetter *g=file.page->text+i;
        int sep=i==first?0:separator(g-1,g);
        if(sep)clipboard[n++]=sep;
        if(g->code>=32) n+=utf8_write(clipboard+n,g->code);
    }
    clipboard[n]=0;clipboard_record();
    if(n+6<(int)sizeof clipboard)toast(S_COPY,"Metin kopyalandı.");
    logf_("Paper: copied bytes=%d\n",n);
}
static bool matches(int start,int *end){
    const char *query=r.term;
    const PaperLetter *text=file.page->text;
    int count=file.page->count,i=start;
    while(*query){
        if(i==count)return false;
        u32 wanted=lower_ch(utf8_next(&query));
        if(i>start&&wanted==' '&&separator(text+i-1,text+i))continue;
        if(lower_ch(text[i].code)!=wanted)return false;
        i++;
    }
    *end=i-1;return true;
}
static void find(bool reverse,bool reset){
    if(!file.page||!*r.term)return;
    int wanted=reset?1:r.current+(reverse?-1:1);
    if(wanted>r.hits)wanted=1;
    if(wanted<1)wanted=r.hits;
    r.match_a=r.match_b=-1;r.hits=r.current=0;
    for(int i=0;i<(int)file.page->count;i++){
        int end;
        if(matches(i,&end)&&++r.hits==wanted){
            r.current=wanted;r.match_a=i;r.match_b=end;
            const PaperLetter *q=file.page->text+i;
            r.x=q->x-r.view.w/3;r.y=q->y-r.view.h/3;
        }
    }
    r.selection_a=r.selection_b=-1;dirty=true;
    logf_("Paper: matches=%d active=%d\n",r.hits,r.current);
}
static bool submit(int action,const char *line){
    if(!file.page||r.mode!=VIEWING)return true;
    if(action==GOTO){
        for(const char *p=line;*p;p++)if(*p<'0'||*p>'9'){modal_error("Bir sayfa numarası gir.");return false;}
        int n=parse_int(line);
        if(n<1||n>file.pages){modal_error("Bu sayfa belgede yok.");return false;}
        change(n-1);
    }else{
        if(strlen(line)>=sizeof r.term){modal_error("Biraz daha kısa bir metin gir.");return false;}
        COPY(r.term,line);clear_selection();find(false,true);
    }
    return true;
}
static void magnify(int direction){
    if(!file.page)return;
    int base=file.size[r.number][(r.angle/90)&1];
    int percent=file.page->width*100/base;
    r.zoom=clamp(percent+(direction>0?20:-20),20,400);
    int w,h;scale(&w,&h);
    r.x=(int)((i64)(r.x+r.view.w/2)*w/file.page->width)-r.view.w/2;
    r.y=(int)((i64)(r.y+r.view.h/2)*h/file.page->height)-r.view.h/2;
    r.resize_at=now+80;r.changed=true;dirty=true;
}
static void share(void){
    if(file.id){launch(APP_TRANSFER,file.id);return;}
    size_t size;const u8 *manual=user_manual(&size);
    int id=fs_unique(FS_DOCS,NODE_PDF,"Pruva ilk adımlar",".pdf");
    if(id<0||!fs_write(id,manual,size)){
        if(id>=0){fs_trash(id);fs_remove(id);}
        toast(S_WARNING,"Belge kaydedilemedi. Boş alanı kontrol et.");return;
    }
    toast(S_CHECK,"Kılavuz Belgeler’e kaydedildi.");
    logf_("Paper: manual saved id=%d\n",id);
}
static void action(int act){
    if(act==BACK){shelf();return;}
    if(act==IMPORT){launch(APP_TRANSFER,-1);return;}
    if(r.mode!=VIEWING||!file.page)return;
    switch(act){
        case PREV:if(r.number>0)change(r.number-1);break;
        case NEXT:if(r.number+1<file.pages)change(r.number+1);break;
        case LESS:case MORE:magnify(act==MORE?1:-1);break;
        case ROTATE:r.angle=(r.angle+90)%360;change(r.number);break;
        case WIDTH:case FIT:
            r.fit=act==FIT&&(!r.fit||r.zoom);r.zoom=0;r.x=r.y=0;r.resize_at=0;r.changed=true;break;
        case SHARE:share();break;
        case FIND:prompt("Sayfada bul","Görüntülenen sayfada aranacak metni gir.",r.term,"Bul",FIND,submit);break;
        case GOTO:{
            char s[16],line[72];FMT(s,"%d",r.number+1);FMT(line,"1 ile %d arasında bir sayfa numarası gir.",file.pages);
            prompt("Sayfaya git",line,s,"Git",GOTO,submit);break;
        }
        case COPY_TEXT:copy_text();break;
        case NEXT_MATCH:case PREV_MATCH:find(act==PREV_MATCH,false);break;
        case CANCEL_FIND:*r.term=0;clear_selection();break;
        case ABOUT:
            toast(S_INFO,file.page->omitted==OMIT_FONT?
                "Bazı harfler sistem yazı tipiyle gösteriliyor.":
                "Bazı öğeler atlandı. Belgeyi imzalamadan önce özgün dosyayı kontrol et.");break;
    }
    dirty=true;
}
static int closest(int x,int y){
    const PaperPage *p=file.page;
    int best=-1,score=0x7fffffff;
    for(int i=0;i<(int)p->count;i++){
        const PaperLetter *g=p->text+i;
        int u=x-r.page.x,v=y-r.page.y;
        int dx=abs_i(u-clamp(u,g->x,g->x+g->w)),dy=abs_i(v-clamp(v,g->y,g->y+g->h));
        int distance=dx+dy*4;
        if(distance<score){score=distance;best=i;}
        if(!score)break;
    }
    return best;
}
void reader_event(Event e,Hit h){
    if(e.type==EV_KEY){
        int k=e.key;bool ctrl=e.mods&MOD_CTRL;
        if(k==KEY_ESC){
            if(*r.term||has_selection())action(CANCEL_FIND);
            else action(BACK);
            return;
        }
        if(k==KEY_O&&ctrl){
            if(e.mods&MOD_SHIFT)action(IMPORT);
            else picker_open(APP_PAPER,NODE_PDF,file.id>=FS_FIRST&&document_item(file.id)?node(file.id)->parent:FS_DOCS);
            return;
        }
        if(r.mode==SHELF){
            int n=titles();
            if(k==KEY_UP||k==KEY_DOWN)r.selected+=k==KEY_UP?-1:1;
            if(k==KEY_HOME)r.selected=0;
            if(k==KEY_END)r.selected=n-1;
            if(k==KEY_PGUP||k==KEY_PGDN)r.selected+=k==KEY_PGUP?-r.rows:r.rows;
            r.selected=clamp(r.selected,0,n-1);r.top=clamp(r.top,max(0,r.selected-r.rows+1),r.selected);
            if(k==KEY_ENTER)reader_begin(list[r.selected]);
            dirty=true;return;
        }
        if(r.mode!=VIEWING||!file.page)return;
        if(k==KEY_S&&ctrl&&!file.id)action(SHARE);
        if(k==KEY_E&&ctrl)action(SHARE);
        if(k==KEY_C&&ctrl)action(COPY_TEXT);
        if(k==KEY_A&&ctrl&&file.page->count){r.selection_a=0;r.selection_b=file.page->count-1;}
        if(k==KEY_F&&ctrl)action(FIND);
        if(k==KEY_G&&ctrl)action(GOTO);
        if(k==KEY_F3)action(!*r.term?FIND:(e.mods&MOD_SHIFT)?PREV_MATCH:NEXT_MATCH);
        if(k==KEY_LEFT||k==KEY_PGUP)action(PREV);
        if(k==KEY_RIGHT||k==KEY_PGDN)action(NEXT);
        if(k==KEY_HOME)change(0);
        if(k==KEY_END)change(file.pages-1);
        if(k==KEY_UP||k==KEY_DOWN)r.y+=k==KEY_UP?-63:63;
        if(k==KEY_R)action(ROTATE);
        if(k==KEY_0)action(FIT);
        if(k==KEY_9&&ctrl)action(WIDTH);
        if(e.ch=='+'||e.ch=='-'||k==KEY_EQUAL||k==KEY_MINUS)action(e.ch=='+'||(k==KEY_EQUAL&&ctrl)?MORE:LESS);
        dirty=true;return;
    }
    if(e.type==EV_SCROLL){
        if(r.mode==SHELF)r.top+=e.scroll;
        else if(r.mode==VIEWING){
            if(e.mods&MOD_CTRL)magnify(-e.scroll);
            else if(e.mods&MOD_SHIFT)r.x+=e.scroll*68;
            else r.y+=e.scroll*68;
        }
        dirty=true;return;
    }
    if(r.mode==VIEWING&&file.page&&((e.type==EV_PRESS&&e.button==1)||e.type==EV_MOVE)){
        if(h.action==VERTICAL)r.y=(r.page.h+42-r.view.h)*(e.y-h.r.y-h.index/2)/max(1,h.r.h-h.index);
        else if(h.action==HORIZONTAL)r.x=(r.page.w+46-r.view.w)*(e.x-h.r.x-h.index/2)/max(1,h.r.w-h.index);
        else if(h.action==SELECT){
            int n=closest(e.x,e.y);
            if(e.type==EV_PRESS)r.selection_a=n;
            r.selection_b=n;
        }else return;
        dirty=true;return;
    }
    if(e.type!=EV_RELEASE||e.button!=1)return;
    if(h.action==OPEN&&r.mode==SHELF){reader_begin(h.index);return;}
    action(h.action);
}
