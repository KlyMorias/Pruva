/* Local "Open" and "Save As". Work in file numbers and re-check the
 * selected item at acceptance. No dependency on the Files window, its
 * active tab or the clipboard. USB input stays in the read-only importer. */
#include "apps.h"
#include "picker.h"

enum Focus { ROW,NAME,SEARCH,PATH,CREATE };
enum { CANCEL=1,ACCEPT,SIDE,ITEM,UP,NEW_DIR,ADDRESS,FIND,FILE_NAME,DEVICE,SCROLL,BACK };
enum { RECENT=-1, HISTORY=24 };
static const int places[]={FS_ROOT,FS_DOCS,FS_PICTURES,FS_MUSIC,FS_DESK,RECENT};
static const int marks[]={S_HOME,S_FOLDER,S_IMAGE,S_MUSIC,S_MONITOR,S_CLOCK};
static const char *const labels[]={"Ana Klasör","Belgeler","Resimler","Müzik","Masaüstü","Son değişenler"};
static const char *kind_label(int k){
    switch(k){
        case NODE_PICTURE:return "Görüntüler";
        case NODE_NOTE:return "Metin dosyaları";
        case NODE_SONG:return "MIDI dosyaları";
        case NODE_AUDIO:return "Ses dosyaları";
        case NODE_ARCHIVE:return "ZIP arşivleri";
        case NODE_TABLE:return "CSV, TSV, XLSX ve ODS";
        case NODE_WORD:return "DOCX ve ODT";
        case NODE_ICAL:return "Takvim · ICS";
        case NODE_VIDEO:return "AVI videoları";
        case NODE_PDF:return "PDF belgeleri";
        case NODE_PROGRAM:return "PVA uygulamaları";
        default:return "Dosyalar";
    }
}
static struct {
    bool active,all;
    enum Focus focus;
    int context,type,dir,at,selected,top,count,visible,last_click,prev_count;
    int items[FS_MAX],previous[HISTORY];
    char name[FS_NAME],query[FS_NAME],new_dir[FS_NAME],error[132];
    SaveInto save;
    u64 click_time;
} p;
static char *path;
static bool valid_dir(int id){return folder(id)&&!fs_child(FS_TRASH,id);}
static bool accepted(int id){
    Node *n=node(id);
    return n&&id!=FS_ROOT&&!fs_child(FS_TRASH,id)&&
        (n->type==p.type||(p.type==NODE_TABLE&&n->type==NODE_BOOK)||(n->type==NODE_WALL&&!p.save&&p.context==APP_PHOTOS));
}
static bool before(int a,int b){
    Node *left=node(a),*right=node(b);
    if(folder(a)!=folder(b))return folder(a);
    if(p.dir==RECENT){
        Date x=left->modified,y=right->modified;
        if(x.year!=y.year)return x.year>y.year;
        if(x.month!=y.month)return x.month>y.month;
        if(x.day!=y.day)return x.day>y.day;
        if(x.hour!=y.hour)return x.hour>y.hour;
        if(x.minute!=y.minute)return x.minute>y.minute;
        if(x.second!=y.second)return x.second>y.second;
        return a>b;
    }
    const char *s=left->name,*t=right->name;
    while(*s&&*t){
        u32 x=lower_ch(utf8_next(&s)),y=lower_ch(utf8_next(&t));
        if(x!=y)return x<y;
    }
    return (*s!=*t)?!*s:a<b;
}
static void scroll_to(int index){
    int n=max(1,p.visible);
    p.top=clamp(p.top,0,max(0,p.count-n));
    if(index>=0)p.top=clamp(p.top,max(0,index+1-n),index);
}
static int position(void){
    for(int i=0;i<p.count;i++)if(p.items[i]==p.selected)return i;
    return -1;
}
static void rebuild(bool reset){
    int n=0;
    if(p.dir!=RECENT&&!valid_dir(p.dir))p.dir=FS_ROOT;
    for(int i=1;i<FS_MAX;i++){
        Node *f=node(i);
        if(!f||(!p.query[0]&&p.dir!=RECENT&&f->parent!=p.dir))continue;
        if(folder(i)){if(!valid_dir(i)||p.dir==RECENT)continue;}
        else if(!accepted(i))continue;
        if(p.query[0]&&!search_match(f->name,p.query))continue;
        p.items[n++]=i;
    }
    for(int step=n/2;step;step/=2){
        for(int i=step;i<n;i++){
            int item=p.items[i],j=i;
            while(j>=step&&before(item,p.items[j-step])){p.items[j]=p.items[j-step];j-=step;}
            p.items[j]=item;
        }
    }
    p.count=n;
    if(reset){
        p.selected=n&&!p.save?p.items[0]:-1;
        p.top=0;p.last_click=-1;
    }else if(position()<0)p.selected=-1;
    scroll_to(-1);
}
static char *field(int focus){
    if(focus==SEARCH)return p.query;
    if(focus==NAME)return p.name;
    if(focus==PATH)return path;
    if(focus==CREATE)return p.new_dir;
    return NULL;
}
static void focus(int f,bool select){
    p.focus=f;
    char *s=field(f);
    p.at=s?(int)strlen(s):0;
    p.all=select&&p.at>0;
    p.error[0]=0;dirty=true;
}
static void fail(const char *why){COPY(p.error,why);dirty=true;}
static void go(int dir,bool remember){
    if(!valid_dir(dir)&&(dir!=RECENT||p.save)){fail("Bu klasör açılamıyor.");return;}
    if(remember&&p.dir!=dir){
        if(p.prev_count==HISTORY){
            memmove(p.previous,p.previous+1,(HISTORY-1)*sizeof *p.previous);p.prev_count--;
        }
        p.previous[p.prev_count++]=p.dir;
    }
    p.dir=dir;p.query[0]=p.new_dir[0]=0;
    rebuild(true);focus(p.save?NAME:ROW,true);
    logf_("Picker: directory=%d entries=%d\n",dir,p.count);
}
static void begin(int context,int type,int dir,const char *name,SaveInto save){
    if(modal_open||ui_mode!=MODE_DESKTOP)return;
    if(!path)path=alloc(FS_PATH,32);
    memset(&p,0,sizeof p);
    p.active=true;p.type=type;p.context=context;p.save=save;
    if(name)COPY(p.name,name);
    p.visible=6;
    modal_open=true;set_popup(POP_CLOSED);
    logf_("Picker: %s type=%d\n",save?"save":"open",type);
    go(valid_dir(dir)?dir:FS_DOCS,false);
}
bool picker_active(void){return p.active;}
void picker_open(int app,int type,int dir){
    if(app>=0&&app<APP_SETUP)begin(app,type,dir,NULL,NULL);
}
void picker_save(int context,int type,int dir,const char *initial,SaveInto save){
    if(save)begin(context,type,dir,initial,save);
}
static void close_picker(void){
    p.active=modal_open=false;dirty=true;
    memset(path,0,FS_PATH);memset(&p,0,sizeof p);
}
static void path_mode(void){
    if(!fs_path(p.dir,path,FS_PATH))*path=0;
    if(p.dir==RECENT){path[0]='/';path[1]=0;}
    focus(PATH,true);
}
static void create_dir(void){
    if(p.dir==RECENT){fail("Önce bir klasör seç.");return;}
    if(!fs_spare_name(p.dir,"Yeni klasör",p.new_dir)){fail("Yeni klasör için yer yok.");return;}
    focus(CREATE,true);
}
static void choose(int index,bool clicked){
    if(index<0||index>=p.count)return;
    int id=p.items[index];
    if(!node(id))return;
    bool twice=clicked&&p.last_click==id&&now-p.click_time<460;
    p.selected=id;scroll_to(index);focus(ROW,false);
    if(p.save&&!folder(id))COPY(p.name,node(id)->name);
    p.last_click=clicked?id:-1;p.click_time=now;
    if(twice&&folder(id))go(id,true);
    else if(twice&&!p.save&&accepted(id)){
        int app=p.context;close_picker();launch(app,id);
    }else if(twice&&p.save)focus(NAME,true);
}
static void open_or_save(void){
    if(p.focus==CREATE){
        if(!valid_name(p.new_dir)){fail("Geçerli bir klasör adı gir.");return;}
        int next=fs_create(p.dir,NODE_FOLDER,p.new_dir);
        if(next<0){fail("Bu ad kullanılıyor veya klasör dolu.");return;}
        go(next,true);return;
    }
    if(p.focus==PATH){
        int id=fs_resolve(p.dir==RECENT?FS_ROOT:p.dir,path);
        if(valid_dir(id)){go(id,true);return;}
        if(!accepted(id)){fail("Konum veya uygun dosya bulunamadı.");return;}
        if(p.save){
            go(node(id)->parent,true);COPY(p.name,node(id)->name);
            focus(NAME,true);return;
        }
        p.selected=id;
    }
    if((p.focus==ROW||p.focus==SEARCH)&&folder(p.selected)){go(p.selected,true);return;}
    if(!p.save){
        int id=p.selected,app=p.context;
        if(!accepted(id)){fail("Açmak istediğin dosyayı seç.");return;}
        close_picker();launch(app,id);return;
    }
    if(p.focus==SEARCH&&accepted(p.selected)){
        int id=p.selected;go(node(id)->parent,true);COPY(p.name,node(id)->name);
        focus(NAME,true);return;
    }
    if(!valid_dir(p.dir)){fail("Kaydedilecek klasörü seç.");return;}
    if(!valid_name(p.name)){focus(NAME,false);fail("Geçerli bir dosya adı gir.");return;}
    if(fs_find(p.dir,p.name)>=0){
        focus(NAME,true);fail("Bu ad kullanılıyor. Farklı bir ad seç.");return;
    }
    const char *err=p.save(p.context,p.dir,p.name);
    if(err){fail(err);return;}
    logf_("Picker: saved parent=%d\n",p.dir);close_picker();
}
static void up(void){
    int id=p.dir;
    if(id==RECENT||!valid_dir(id)){go(FS_ROOT,true);return;}
    if(id!=FS_ROOT){
        go(node(id)->parent,true);p.selected=id;scroll_to(position());
    }
}
static void back(void){
    if(p.prev_count)go(p.previous[--p.prev_count],false);else up();
}
static void cancel(void){
    if(p.focus==CREATE||p.focus==PATH)focus(p.save?NAME:ROW,false);
    else if(p.query[0]||p.focus==SEARCH){*p.query=0;rebuild(true);focus(p.save?NAME:ROW,false);}
    else close_picker();
}
static void key(Event e){
    int k=e.key;
    bool ctrl=e.mods&MOD_CTRL,alt=e.mods&MOD_ALT,shift=e.mods&MOD_SHIFT;
    if(k==KEY_ESC){cancel();return;}
    if(k==KEY_ENTER){open_or_save();return;}
    if(ctrl&&k==KEY_L){path_mode();return;}
    if(ctrl&&k==KEY_F){focus(SEARCH,true);return;}
    if(ctrl&&shift&&k==KEY_N){create_dir();return;}
    if(ctrl&&k>=KEY_1&&k<=KEY_6){go(places[k-KEY_1],true);return;}
    if(alt&&k==KEY_UP){up();return;}
    if(alt&&k==KEY_LEFT){back();return;}
    if(k==KEY_TAB){
        if(p.focus==CREATE||p.focus==PATH)focus(ROW,false);
        else if(p.save){
            int current=p.focus==ROW?0:p.focus==NAME?1:2;
            static const int order[]={ROW,NAME,SEARCH};
            focus(order[(current+(shift?2:1))%3],true);
        }else focus(p.focus==ROW?SEARCH:ROW,true);
        return;
    }
    if((k==KEY_DOWN||k==KEY_UP||k==KEY_PGUP||k==KEY_PGDN||
        ((k==KEY_HOME||k==KEY_END)&&p.focus==ROW))&&p.count&&p.focus!=CREATE){
        int index=position();
        int step=k==KEY_DOWN?1:k==KEY_UP?-1:k==KEY_PGDN?p.visible:-p.visible;
        int target=k==KEY_HOME?0:k==KEY_END?p.count-1:index<0?0:clamp(index+step,0,p.count-1);
        if(p.focus==SEARCH&&index==0&&k==KEY_DOWN)target=0;
        choose(target,false);return;
    }
    if(p.focus==ROW){
        if(k==KEY_BACKSPACE){up();return;}
        if(!ctrl&&!alt&&e.ch>=32)focus(SEARCH,true);
    }
    char *s=field(p.focus);
    if(!s)return;
    int cap=p.focus==PATH?FS_PATH:FS_NAME;
    if(edit_line(e,s,cap,&p.at,&p.all)){
        p.error[0]=0;dirty=true;
        if(p.focus==SEARCH)rebuild(true);
    }
}
void picker_input(Event e,Hit h){
    if(!p.active)return;
    if(e.type==EV_KEY){key(e);return;}
    if(e.type==EV_SCROLL){
        p.top=clamp(p.top+e.scroll*2,0,max(0,p.count-p.visible));dirty=true;return;
    }
    if(h.owner!=OWNER_MODAL)return;
    if(h.action==SCROLL&&(e.type==EV_PRESS||e.type==EV_MOVE)&&pointer_buttons==1){
        int denom=max(1,h.r.h-h.index);
        p.top=clamp((e.y-h.r.y-h.index/2)*(p.count-p.visible)/denom,0,max(0,p.count-p.visible));
        dirty=true;return;
    }
    if(e.type!=EV_RELEASE||e.button!=1)return;
    dirty=true;
    switch(h.action){
        case CANCEL:close_picker();break;
        case ACCEPT:open_or_save();break;
        case ITEM:choose(h.index,true);break;
        case SIDE:if(h.index>=0&&h.index<COUNT(places))go(places[h.index],true);break;
        case UP:up();break;
        case BACK:back();break;
        case NEW_DIR:create_dir();break;
        case ADDRESS:if(p.focus!=CREATE)path_mode();break;
        case FIND:focus(SEARCH,true);break;
        case FILE_NAME:focus(NAME,true);break;
        case DEVICE:close_picker();launch(APP_TRANSFER,-1);break;
    }
}
static void editor(Rect r,int f,int action,int mark,const char *empty){
    bool active=p.focus==(enum Focus)f;
    rounded(r,12,th.field,238);
    border(r,12,active?th.accent:th.line,active?252:180);
    int x=r.x+13;
    if(mark){
        symbol(mark,x-1,cy(r)-9,18,active?th.accent:th.subtle);
        x+=27;
    }
    const char *value=field(f);
    Rect previous=clip;
    int width=right(r)-x-12;
    clip=intersect(previous,box(x-3,r.y,width+6,r.h));
    if(active){
        int caret=twn(M14,value,p.at);
        x-=max(0,caret-width+3);
        if(p.all)rounded(box(x-2,cy(r)-11,tw(M14,value)+4,22),4,th.selected,254);
        else fill(box(x+caret+1,cy(r)-10,2,20),th.accent,255);
        text(x,cy(r),M14,th.ink,value);
    }else if(f==PATH){
        int left=min(0,width-tw(M14,value));
        text(x+left,cy(r),M14,th.ink,value);
    }else trunc_text(x,cy(r),width,M14,*value?th.ink:th.faint,*value?value:empty);
    clip=previous;
    hit(r,action,0);
}
static void draw_rows(Rect r){
    const int step=43;
    p.visible=max(1,(r.h-12)/step);
    scroll_to(-1);
    card(r,15);
    if(!p.count){
        symbol(p.query[0]?S_SEARCH:S_FOLDER,cx(r)-18,cy(r)-41,36,th.faint);
        center(cx(r),cy(r)+26,M15,th.subtle,p.query[0]?"Eşleşen öğe yok":"Burada uygun dosya yok");
    }
    bool global=p.dir==RECENT||p.query[0];
    for(int i=p.top;i<min(p.count,p.top+p.visible);i++){
        int id=p.items[i];
        const Node *n=node(id);if(!n)continue;
        int room=p.count>p.visible?24:12;
        Rect row=box(r.x+6,r.y+6+(i-p.top)*step,r.w-room,step-2);
        if(id==p.selected||is_hot(ITEM,i))rounded(row,10,id==p.selected?th.selected:th.hover,250);
        app_icon(file_icon(id),row.x+9,cy(row)-14,28);
        trunc_text(row.x+48,cy(row)-(global?8:0),row.w-150,B14,th.ink,n->name);
        if(global)trunc_text(row.x+48,cy(row)+10,row.w-153,M12,th.subtle,node(n->parent)->name);
        if(folder(id))symbol(S_RIGHT,right(row)-30,cy(row)-8,16,th.faint);
        else if(n->type!=NODE_WALL){
            char size[32];fs_size(size,sizeof size,n->len);endtext(right(row)-14,cy(row),M13,th.subtle,size);
        }
        hit(row,ITEM,i);
    }
    if(p.count>p.visible){
        Rect rail=box(right(r)-18,r.y+11,16,r.h-22);
        int h=max(26,rail.h*p.visible/p.count);
        rounded(box(rail.x+5,rail.y+p.top*(rail.h-h)/(p.count-p.visible),5,h),2,th.faint,167);
        hit(rail,SCROLL,h);
    }
}
void picker_draw(void){
    rebuild(false);
    owner=OWNER_MODAL;fill(SCREEN,0x041426,87);hit(SCREEN,ACTION_BODY,0);
    int w=min(824,sw-36),h=min(574,sh-30);
    Rect box_=box((sw-w)/2,(sh-h)/2,w,h);
    panel(box_,26,true);int left=box_.x+25,top=box_.y+19,end=right(box_)-25;
    int main=left+178,area=end-main,by=bottom(box_)-64;
    int list_y=top+107;
    int list_end=by-(p.save?96:42);
    text(left+3,top+21,B22,th.ink,p.save?"Farklı kaydet":"Dosya aç");
    text(main,top+22,M14,th.subtle,kind_label(p.type));
    editor(box(end-238,top,238,41),SEARCH,FIND,S_SEARCH,"Tüm klasörlerde ara");
    tool(box(left,top+54,39,38),BACK,0,S_LEFT,"Geri · Alt + ←",false);
    tool(box(left+43,top+54,39,38),UP,0,S_UP,"Bir üst klasör · Alt + ↑",false);
    tool(box(left+118,top+54,39,38),NEW_DIR,0,S_NEWFOLDER,"Yeni klasör · Ctrl + Shift + N",p.focus==CREATE);
    if(p.focus!=PATH){
        if(p.dir==RECENT)strcopy(path,"Son değişenler",FS_PATH);
        else if(!fs_path(p.dir,path,FS_PATH))*path=0;
    }
    bool new_folder=p.focus==CREATE;
    editor(box(main,top+53,area,40),new_folder?CREATE:PATH,ADDRESS,new_folder?S_NEWFOLDER:S_FOLDER,"");
    for(int i=0;i<COUNT(places);i++){
        if(p.save&&places[i]==RECENT)break;
        Rect row=box(left,list_y+5+i*43,160,39);
        bool selected=p.dir==places[i]&&!p.query[0];
        if(selected||is_hot(SIDE,i))rounded(row,11,selected?th.selected:th.hover,240);
        symbol(marks[i],left+12,cy(row)-9,18,selected?th.accent:th.subtle);
        text(left+40,cy(row),selected?B14:M14,selected?th.accent:th.ink,labels[i]);
        hit(row,SIDE,i);
    }
    draw_rows(box(main,list_y,area,list_end-list_y));
    if(p.save){
        text(left+13,by-59,B14,th.subtle,"Dosya adı");
        editor(box(main,by-80,area,42),NAME,FILE_NAME,S_FILE,"Ad gir");
    }
    const char *hint=p.error[0]?p.error:new_folder?"Yeni klasör adını girip Enter’a bas.":
        p.focus==PATH?"Klasör veya dosya yolunu girip Enter’a bas.":"Ctrl + L   Konum      Ctrl + F   Ara      Ctrl + Shift + N   Yeni klasör";
    trunc_text(main+2,by-20,area-5,M13,p.error[0]?th.bad:th.subtle,hint);
    if(!p.save)btn(box(left,by,162,41),DEVICE,0,"Aygıttan al",S_ARROWS,false,false);
    btn(box(end-272,by,121,41),CANCEL,0,"Vazgeç",0,false,false);
    bool entering=(p.focus==ROW||p.focus==SEARCH)&&folder(p.selected);
    const char *label=new_folder?"Oluştur":p.focus==PATH?"Git":p.save&&!entering?"Kaydet":"Aç";
    bool disable=!new_folder&&p.focus!=PATH&&(p.save?!p.name[0]&&!entering:p.selected<0);
    btn(box(end-139,by,139,41),ACCEPT,0,label,new_folder?S_NEWFOLDER:p.save&&!entering?S_SAVE:S_RIGHT,true,disable);
}
