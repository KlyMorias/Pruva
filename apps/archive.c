/* The archive browser never launches a member. The selected item or
 * group is written only after an explicit extract action. */
#include "apps.h"
#include "picker.h"
#include "archive.h"
#include "exchange.h"

enum { ROW=1,LIBRARY,PICK,FOLDERS,VERIFY,ONE,EVERY,EXPORT,SCROLL };
static int file=-1,selected,top,visible=5,list[FS_MAX],items;
static bool verified;
static ZipIndex index_;
static u32 revision;
static const char *error;
static u64 last_click;
static bool exists(int i){return i>=FS_FIRST&&node(i)&&node(i)->type==NODE_ARCHIVE&&!fs_child(FS_TRASH,i);}
static void refresh(void){
    if(file>=0&&(!exists(file)||file_revision[file]!=revision))archive_begin(-1);
    if(file<0){
        items=0;
        for(int i=FS_FIRST;i<FS_MAX;i++)if(exists(i))list[items++]=i;
    }else items=error?0:index_.count;
    selected=clamp(selected,0,max(0,items-1));
    top=clamp(top,0,max(0,items-visible));
}
void archive_begin(int arg){
    error=NULL;verified=false;top=selected=0;last_click=0;
    file=exists(arg)?arg:-1;
    if(file>=0){
        revision=file_revision[file];
        error=archive_open(file,&index_);
        logf_("ZIP: opened id=%d entries=%d ok=%d\n",file,error?0:index_.count,!error);
    }
    dirty=true;
}
static void extract(int member,bool check){
    if(!exists(file)||error)return;
    int root;
    const char *why=archive_extract(file,revision,member,check,&root);
    if(why){toast(S_WARNING,why);verified=false;return;}
    if(member<0)verified=true;
    if(check){toast(S_CHECK,"Arşivdeki dosyaların bütünlüğü doğrulandı.");return;}
    launch(APP_FILES,root);
    toast(S_CHECK,"Dosyalar yeni bir klasöre çıkarıldı.");
}
static void row(Rect r,int pos){
    bool pick=selected==pos;
    bool lib=file<0;
    const ZipEntry *item=lib?NULL:index_.entries+pos;
    Node *n=lib?node(list[pos]):NULL;
    const char *name=lib?n->name:item->path;
    int sym=lib?S_ARCHIVE:item->folder?S_FOLDER:S_FILE;
    if(pick||is_hot(ROW,pos))rounded(r,11,pick?th.selected:th.hover,233);
    symbol(sym,r.x+12,cy(r)-9,18,pick&&!th.dark?th.accent:th.subtle);
    trunc_text(r.x+42,cy(r),r.w-259,pick?B14:M14,th.ink,name);
    char q[48];
    if(lib)COPY(q,node(n->parent)->name);
    else if(item->folder)COPY(q,"Klasör");
    else if(item->method)size_str(q,sizeof q,item->packed);
    else COPY(q,"Saklandı");
    trunc_text(right(r)-200,cy(r),103,M13,th.subtle,q);
    if(lib||!item->folder){
        size_str(q,sizeof q,lib?n->len:item->size);
        endtext(right(r)-14,cy(r),M13,th.ink,q);
    }
    hit(r,ROW,pos);
}
void archive_draw(Rect r){
    refresh();
    int x=r.x+23,y=r.y+15,w=r.w-46,end=x+w;
    char info[108],a[36],b[36];
    bool lib=file<0;
    if(lib){
        text(x,y+17,B22,th.ink,"ZIP arşivleri");
        text(x,y+46,M13,th.subtle,"Dosyalar’da öğeleri seç ve Ctrl + Shift + Z tuşlarına bas.");
        btn(box(end-154,y+8,154,38),FOLDERS,0,"Dosyaları aç",S_FOLDER,false,false);
    }else{
        tool(box(x,y+12,36,36),LIBRARY,0,S_LEFT,"Arşivler · Esc",false);
        app_icon(I_ARCHIVE,x+47,y+5,47);
        trunc_text(x+108,y+18,w-236,B18,th.ink,node(file)->name);
        size_str(b,sizeof b,node(file)->len);
        if(!error){
            size_str(a,sizeof a,index_.total);
            FMT(info,"%d öğe   ·   %s arşiv   ·   %s açılmış",index_.count,b,a);
        }else FMT(info,"ZIP    ·    %s",b);
        trunc_text(x+108,y+43,w-236,M13,th.subtle,info);
        btn(box(end-117,y+11,117,37),EXPORT,0,"Dışa aktar",S_ARROWS,false,false);
    }
    y+=72;
    if(error){
        symbol(S_WARNING,cx(r)-20,y+47,40,th.bad);
        center(cx(r),y+121,B18,th.ink,"Arşiv açılamadı");
        paragraph(x+35,y+153,w-70,M14,th.subtle,24,error);return;
    }
    Rect pane=box(x,y,w,bottom(r)-y-80);
    card(pane,16);
    int ty=y+21;
    text(x+22,ty,B13,th.subtle,lib?"Arşiv adı":"Dosya yolu");
    text(end-215,ty,B13,th.subtle,lib?"Konum":"Sıkıştırılmış");
    endtext(end-28,ty,B13,th.subtle,"Boyut");
    fill(box(x+12,y+41,w-24,1),th.line,202);
    visible=max(1,(pane.h-52)/36);
    top=clamp(top,0,max(0,items-visible));
    for(int i=0;i<visible&&top+i<items;i++)row(box(x+7,y+46+36*i,w-21,35),top+i);
    if(items>visible){
        Rect track=box(end-12,y+47,9,pane.h-57);
        int slider=max(24,track.h*visible/items);
        rounded(box(track.x+1,track.y+(track.h-slider)*top/(items-visible),5,slider),3,th.faint,157);
        hit(track,SCROLL,slider);
    }
    if(!items)center(cx(pane),cy(pane)+15,M15,th.subtle,lib?"Henüz bir ZIP arşivi yok.":"Bu arşiv boş.");
    int fy=bottom(r)-58;
    if(lib){
        btn(box(x,fy,139,38),PICK,0,"İçe aktar",S_DOWNLOAD,false,false);
        if(items)btn(box(end-117,fy,117,38),ONE,0,"Aç",S_RIGHT,true,false);
    }else{
        btn(box(x,fy,143,38),VERIFY,0,verified?"Doğrulandı":"Doğrula · F5",verified?S_CHECK:S_SEARCH,false,false);
        btn(box(end-327,fy,153,38),ONE,0,"Seçileni çıkar",0,false,!items);
        btn(box(end-163,fy,163,38),EVERY,0,"Tümünü çıkar",S_FOLDER,true,!items);
    }
}
static void focus(int i){
    selected=clamp(i,0,max(0,items-1));
    top=clamp(top,max(0,selected-visible+1),selected);
    dirty=true;
}
void archive_event(Event e,Hit h){
    refresh();
    int a=e.type==EV_RELEASE&&e.button==1?h.action:0;
    if(e.type==EV_KEY){
        int k=e.key;
        if(k==KEY_ESC||k==KEY_BACKSPACE)a=LIBRARY;
        if(k==KEY_UP||k==KEY_DOWN){focus(selected+(k==KEY_UP?-1:1));return;}
        if(k==KEY_HOME||k==KEY_END){focus(k==KEY_HOME?0:items-1);return;}
        if(k==KEY_PGUP||k==KEY_PGDN){focus(selected+visible*(k==KEY_PGUP?-1:1));return;}
        if(k==KEY_ENTER)a=e.mods&MOD_CTRL?EVERY:ONE;
        if(k==KEY_F5)a=VERIFY;
        if(e.mods&MOD_CTRL){
            if(k==KEY_E)a=EXPORT;
            if(k==KEY_O){
                if(e.mods&MOD_SHIFT)a=PICK;
                else{picker_open(APP_ARCHIVE,NODE_ARCHIVE,exists(file)?node(file)->parent:FS_DOCS);return;}
            }
        }
    }
    if(e.type==EV_SCROLL){top+=e.scroll*2;dirty=true;return;}
    if(h.action==SCROLL&&(e.type==EV_PRESS||e.type==EV_MOVE)){
        top=(e.y-h.r.y-h.index/2)*(items-visible)/max(1,h.r.h-h.index);
        dirty=true;return;
    }
    if(a==ROW&&h.index<items){
        if(h.index==selected&&last_click&&now-last_click<480){last_click=0;a=ONE;}
        else{focus(h.index);last_click=now;return;}
    }
    if(!a)return;
    dirty=true;
    switch(a){
        case LIBRARY:archive_begin(-1);break;
        case FOLDERS:launch(APP_FILES,FS_DOCS);break;
        case PICK:launch(APP_TRANSFER,-1);break;
        case EXPORT:if(exists(file))launch(APP_TRANSFER,file);break;
        case VERIFY:if(exists(file))extract(-1,true);break;
        case ONE:case EVERY:
            if(!items)break;
            if(file<0)archive_begin(list[selected]);
            else extract(a==ONE?selected:-1,false);
            break;
    }
}
