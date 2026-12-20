#include "apps.h"
#include "picker.h"
#include "publish.h"
#include "textops.h"
enum {NEW=1,ITEM,EDIT,RENAME,SAVE,UNDO,REDO,REMOVE,FIND,CLOSE_FIND,FIELD,SHOW_REPLACE,PREV,NEXT,CASE,ONE,EVERY,PDF,BROWSE};
enum {LIMIT=32768,LINE_H=25,HISTORY=12,QUERY=128};
typedef struct {int caret,anchor;char text[LIMIT];} Version;
static Version doc;
static struct {
    char term[QUERY],replacement[QUERY];
    Search result;
    bool open,change,match_case,all;
    int index,pos;
} search;
static Version *history;
static int past,future;
static int active=-1,list_top,scroll;
static int lines[LIMIT+1],nlines,wrap_width=-1;
static Rect edit,list_area;
static bool changed;
static u64 changed_at;
static int items[FS_MAX],items_n;
static bool valid(int id){return id>=FS_FIRST&&node(id)&&node(id)->type==NODE_NOTE&&!fs_child(FS_TRASH,id);}
static int first_note(void){
    for(int i=FS_FIRST;i<FS_MAX;i++)if(valid(i))return i;
    return -1;
}
static void update(void){
    changed=true;dirty=true;changed_at=now;wrap_width=-1;
}
static void checkpoint(void){
    if(past==HISTORY){memmove(history,history+1,(HISTORY-1)*sizeof *history);past--;}
    history[past++]=doc;future=0;
}
static void undo(bool redo){
    if(redo){
        if(!future)return;
        Version *saved=&history[HISTORY-future--];
        Version old=doc;doc=*saved;history[past++]=old;
    }else{
        if(!past)return;
        Version old=doc;doc=history[--past];history[HISTORY-1-future++]=old;
    }
    update();
}
bool notes_flush(void){
    if(!changed)return true;
    if(!valid(active))return false;
    if(!fs_write(active,doc.text,strlen(doc.text))){
        toast(S_WARNING,"Not için yeterli depolama alanı yok.");changed_at=now+9000;return false;
    }
    changed=false;dirty=true;return true;
}
bool notes_allow_trash(int id){
    return !changed||!fs_child(id,active)||notes_flush();
}
static void load(int id){
    if(changed&&!notes_flush())return;
    if(valid(id)&&node(id)->len>=LIMIT){toast(S_WARNING,"Not bu düzenleyici için çok uzun.");return;}
    search.open=false;active=valid(id)?id:-1;scroll=0;past=future=0;wrap_width=-1;
    memset(&doc,0,sizeof doc);
    if(active>=0)COPY(doc.text,(const char*)fs_data(active));
    dirty=true;
}
void notes_begin(int arg){
    if(!history)history=alloc(sizeof(Version)*HISTORY,64);
    int id=valid(arg)?arg:valid(active)?active:first_note();
    if(id<0)id=fs_unique(FS_DOCS,NODE_NOTE,"Yeni not",".txt");
    if(id!=active||!changed)load(id);
}
void new_note(int parent){
    if(!notes_flush())return;
    int id=fs_unique(parent,NODE_NOTE,"Yeni not",".txt");
    if(id<0){toast(S_WARNING,"Yeni not oluşturulamadı.");return;}
    list_top=0;launch(APP_NOTES,id);
}
void notes_tick(void){
    if(changed&&now>=changed_at+500)notes_flush();
    if(active>=0&&!valid(active)&&!changed)load(first_note());
}
static void wrap(void){
    if(wrap_width==edit.w)return;
    wrap_width=edit.w;nlines=0;
    int start=0;
    do{
        lines[nlines++]=start;
        const char *p=doc.text+start,*last=NULL;int width=0;
        while(*p&&*p!='\n'){
            const char *prev=p;u32 ch=utf8_next(&p);
            width+=twn(R16,prev,p-prev);
            if(width>edit.w-9&&prev>doc.text+start){
                p=last?last:prev;break;
            }
            if(ch==' ')last=p;
        }
        if(!*p){lines[nlines]=p-doc.text;break;}
        if(*p=='\n')p++;
        start=p-doc.text;
    }while(nlines<LIMIT);
}
static int line_of(int pos){
    int i=0;while(i+1<nlines&&lines[i+1]<=pos)i++;return i;
}
static int line_end(int j){
    int pos=lines[j+1];
    if(pos>lines[j]&&doc.text[pos-1]=='\n')pos--;
    return pos;
}
static int line_x(int j,int pos){return twn(R16,doc.text+lines[j],max(0,pos-lines[j]));}
static int index_at(int j,int px){
    if(!nlines)return 0;
    j=clamp(j,0,nlines-1);int i=lines[j],end=line_end(j),x=0;
    while(i<end){
        int next=next_char(doc.text,i),width=twn(R16,doc.text+i,next-i);
        if(x+width/2>px)break;
        x+=width;i=next;
    }
    return i;
}
static void see_caret(void){
    if(!edit.w)return;
    wrap();int row=line_of(doc.caret),rows=max(1,edit.h/LINE_H);
    scroll=clamp(scroll,max(0,row-rows+1),row);
    dirty=true;
}
static void replace(const char *s);
static void seek_match(bool back,bool step){
    int a=min(doc.caret,doc.anchor),b=max(doc.caret,doc.anchor);
    int from=back?a:step?b:a;
    search.result=text_search(doc.text,search.term,search.match_case,from,back);
    if(search.result.count){
        doc.anchor=search.result.selected.start;doc.caret=search.result.selected.end;
    }else doc.caret=doc.anchor=a;
    see_caret();dirty=true;
}
static void set_field(int i){
    search.index=i;
    search.pos=strlen(i?search.replacement:search.term);
    search.all=true;dirty=true;
}
static void open_search(bool substitutions){
    int a=min(doc.caret,doc.anchor),length=abs_i(doc.caret-doc.anchor);
    if(!search.open&&length>0&&length<QUERY){
        char copy[QUERY];
        memcpy(copy,doc.text+a,length);copy[length]=0;
        if(!strchr(copy,'\n')&&!strchr(copy,'\t'))COPY(search.term,copy);
    }
    search.open=true;search.change=substitutions;
    set_field(0);seek_match(false,false);
}
static void change_match(bool all){
    if(!search.result.count||!*search.term)return;
    if(all){
        char new_text[LIMIT];
        int n=text_replace_all(doc.text,search.term,search.replacement,search.match_case,new_text,LIMIT);
        if(n<0){toast(S_WARNING,"Metin boyutu sınırı aşıldı. Değişiklik yapılmadı.");return;}
        if(n){
            checkpoint();COPY(doc.text,new_text);doc.caret=doc.anchor=0;update();
            char label[64];FMT(label,"%d eşleşme değiştirildi.",n);
            toast(S_CHECK,label);logf_("Notes: replace all count=%d\n",n);
        }
    }else replace(search.replacement);
    seek_match(false,false);
}
static void find_action(int action,int which){
    switch(action){
        case CLOSE_FIND:search.open=false;break;
        case CASE:search.match_case=!search.match_case;seek_match(false,false);break;
        case PREV:case NEXT:seek_match(action==PREV,true);break;
        case SHOW_REPLACE:search.change=!search.change;if(!search.change)set_field(0);break;
        case ONE:case EVERY:change_match(action==EVERY);break;
        case FIELD:set_field(which);break;
    }
    dirty=true;
}
static void search_key(Event e){
    bool ctrl=e.mods&MOD_CTRL,shift=e.mods&MOD_SHIFT;
    int k=e.key;
    if(k==KEY_ESC){search.open=false;dirty=true;return;}
    if(k==KEY_TAB){search.change=true;set_field(!search.index);return;}
    if(ctrl&&(k==KEY_Z||k==KEY_Y)){
        undo(k==KEY_Y||shift);seek_match(false,false);return;
    }
    if(k==KEY_ENTER&&search.change&&search.index){change_match(ctrl);return;}
    if(k==KEY_ENTER||k==KEY_F3){seek_match(shift,true);return;}
    if((e.mods&MOD_ALT)&&k==KEY_C){find_action(CASE,0);return;}
    char *s=search.index?search.replacement:search.term;
    if(edit_line(e,s,QUERY,&search.pos,&search.all)){
        if(!search.index)seek_match(false,false);
        dirty=true;
    }
}
static void field(Rect r,int i){
    bool selected=search.index==i;
    const char *s=i?search.replacement:search.term;
    rounded(r,6,th.card,255);border(r,6,selected?th.accent:th.line,255);
    Rect prev=clip;clip=intersect(clip,inset(r,5));
    int at=selected?search.pos:0,px=twn(M14,s,at);
    int x=r.x+10-max(0,px-r.w+23);
    if(selected&&search.all&&*s)rounded(box(x-1,cy(r)-10,tw(M14,s)+2,20),3,th.accent,61);
    if(*s)text(x,cy(r),M14,th.ink,s);
    else text(x,cy(r),M14,th.faint,i?"Yeni metin":"Metinde ara");
    if(selected&&(!search.all||!*s))fill(box(x+px,cy(r)-9,1,18),th.accent,255);
    clip=prev;hit(r,FIELD,i);
}
static int find_bar(int x,int y,int w){
    int end=x+w;
    tool(box(x,y,28,34),SHOW_REPLACE,0,search.change?S_DOWN:S_RIGHT,"Değiştir · Ctrl + H",false);
    field(box(x+32,y,w-268,34),0);
    char buf[50];FMT(buf,"%d / %d",search.result.index,search.result.count);
    endtext(end-169,y+17,M12,*search.term&&!search.result.count?th.bad:th.subtle,buf);
    chip(box(end-160,y,42,34),CASE,0,"Aa",search.match_case);
    tool(box(end-114,y,34,34),PREV,0,S_UP,"Önceki · Shift + Enter",false);
    tool(box(end-76,y,34,34),NEXT,0,S_DOWN,"Sonraki · Enter",false);
    tool(box(end-36,y,34,34),CLOSE_FIND,0,S_CLOSE,"Kapat · Esc",false);
    if(!search.change)return 47;
    field(box(x+32,y+41,w-268,34),1);
    btn(box(end-229,y+41,93,34),ONE,0,"Değiştir",0,false,!search.result.count);
    btn(box(end-130,y+41,130,34),EVERY,0,"Tümünü değiştir",0,true,!search.result.count);
    return 88;
}
static bool goto_line(int file,const char *s){
    if(file!=active||!*s)return false;
    int n=0;
    for(;*s;s++){
        if(*s<'0'||*s>'9'||n>LIMIT){modal_error("Satır numarası gir.");return false;}
        n=10*n+*s-'0';
    }
    int p=0;
    for(;n>1&&doc.text[p];p++)if(doc.text[p]=='\n')n--;
    if(n!=1){modal_error("Bu satır bulunamadı.");return false;}
    doc.caret=doc.anchor=p;search.open=false;see_caret();return true;
}
static const char *save_copy(int id,int dir,const char *name){
    if(!valid(id)||id!=active||!valid_name(name))return "Geçerli bir dosya adı gir.";
    int file=fs_create(dir,NODE_NOTE,name);
    if(file<0)return "Ad kullanımda veya klasör dolu.";
    if(!fs_write(file,doc.text,strlen(doc.text))){
        fs_trash(file);fs_remove(file);return "Yeterli boş alan yok.";
    }
    load(file);list_top=0;
    if(volume&&!fs_save())toast(S_WARNING,"Kopya bellekte kaldı. Disk kaydı başarısız.");
    else toast(S_CHECK,"Notun kopyası oluşturuldu.");
    logf_("Notes: saved copy id=%d\n",file);
    return NULL;
}
static void copy_as(void){
    if(!notes_flush()||!valid(active))return;
    char spare[FS_NAME];
    if(fs_spare_name(node(active)->parent,node(active)->name,spare))
        picker_save(active,NODE_NOTE,node(active)->parent,spare,save_copy);
}
static void elide_name(char *dst,int cap,const char *s){
    strcopy(dst,s,cap);int n=strlen(dst);
    if(n>=4&&!strcmp(dst+n-4,".txt"))dst[n-4]=0;
}
static void side(Rect r){
    int x=r.x+13,y=r.y+14;
    Rect old=clip;clip=intersect(clip,r);
    rounded(box(r.x,r.y-20,r.w+18,r.h+20),18,th.sidebar,65);
    btn(box(x,y,r.w-70,39),NEW,0,"Yeni not",S_PLUS,true,false);
    tool(box(right(r)-51,y,38,39),BROWSE,0,S_FOLDER,"Dosya aç · Ctrl + O",false);
    items_n=0;
    for(int i=FS_MAX-1;i>=FS_FIRST;i--)if(valid(i))items[items_n++]=i;
    list_area=box(x,y+54,r.w-26,r.h-84);
    clip=intersect(clip,list_area);int vis=max(1,list_area.h/70);
    list_top=clamp(list_top,0,max(0,items_n-vis));
    for(int i=list_top;i<items_n;i++){
        int id=items[i];Node *n=node(id);
        Rect b=box(x,list_area.y+(i-list_top)*70,r.w-26,63);
        if(b.y>bottom(list_area))break;
        if(id==active||is_hot(ITEM,id))rounded(b,11,id==active?th.card:th.hover,255);
        char name[FS_NAME];elide_name(name,sizeof name,n->name);
        trunc_text(x+13,b.y+20,b.w-26,B14,th.ink,name);
        const char *s=id==active?doc.text:(const char*)fs_data(id);
        char preview[86];COPY(preview,s);
        char *breakat=strchr(preview,'\n');if(breakat)*breakat=0;
        trunc_text(x+13,b.y+43,b.w-26,M12,th.faint,*preview?preview:"Boş not");
        hit(b,ITEM,id);
    }
    clip=old;
}
static void editor(Rect r){
    edit=r;wrap();
    int height=r.h/LINE_H;
    scroll=clamp(scroll,0,max(0,nlines-height));
    int a=min(doc.caret,doc.anchor),b=max(doc.caret,doc.anchor);
    Rect old=clip;clip=intersect(clip,r);int line=line_of(doc.caret);
    int top=r.y+12;
    if(!doc.text[0])text(r.x+3,top,R16,th.faint,"Yazmaya başla…");
    for(int i=scroll;i<min(nlines,scroll+height+1);i++){
        int start=lines[i],end=line_end(i),y=top+(i-scroll)*LINE_H;
        if(a!=b&&a<=end&&b>start){
            int left=line_x(i,max(start,a)),rt=line_x(i,min(b,end));
            fill(box(r.x+left,y-12,max(4,rt-left),24),th.accent,69);
        }
        char str[768];int n=min(end-start,(int)sizeof str-1);
        memcpy(str,doc.text+start,n);str[n]=0;text(r.x,y,R16,th.ink,str);
        if(i==line&&foreground()==APP_NOTES&&!modal_open&&!search.open&&a==b){
            fill(box(r.x+line_x(i,doc.caret),y-10,2,21),th.accent,255);
        }
    }
    if(nlines>height){
        int size=max(12,r.h*height/nlines);
        rounded(box(right(r)-4,r.y+(r.h-size)*scroll/(nlines-height),4,size),2,th.faint,123);
    }
    hit(r,EDIT,0);clip=old;
}
void notes_draw(Rect r){
    int sidebar=r.w>=720?208:170;
    window_paper(r,sidebar);
    side(box(r.x,r.y,sidebar,r.h));
    int x=r.x+sidebar+24,y=r.y+17,w=r.w-sidebar-48;
    if(!valid(active)){
        center(x+w/2,cy(r),M16,th.subtle,"Bir not seç veya yeni bir not oluştur.");return;
    }
    char name[FS_NAME];elide_name(name,sizeof name,node(active)->name);
    int space=w-259;
    trunc_text(x,y+18,space,B20,th.ink,name);
    int px=min(x+tw(B20,name)+6,x+space+1);
    tool(box(px,y+2,32,32),RENAME,0,S_PEN,"Yeniden adlandır",false);
    tool(box(x+w-217,y+1,34,34),PDF,0,S_PAPER,"PDF olarak kaydet · Ctrl + P",false);
    tool(box(x+w-181,y+1,34,34),FIND,0,S_SEARCH,"Bul · Ctrl + F",search.open);
    tool(box(x+w-145,y+1,34,34),UNDO,0,S_UNDO,"Geri al",false);
    tool(box(x+w-109,y+1,34,34),REDO,0,S_REFRESH,"Yinele",false);
    tool(box(x+w-73,y+1,34,34),SAVE,0,S_SAVE,"Kaydet",false);
    tool(box(x+w-37,y+1,34,34),REMOVE,0,S_TRASH,"Çöpe taşı",false);
    fill(box(x,y+52,w,1),th.line,255);
    int extra=search.open?find_bar(x,y+63,w):0;
    editor(box(x,y+72+extra,w,r.h-139-extra));
    int py=bottom(r)-25;
    char info[80];int n=0,words=0,row=1,col=1;const char *p=doc.text;
    bool separator=true;
    while(*p){
        int at=p-doc.text;u32 ch=utf8_next(&p);n++;
        if(at<doc.caret){if(ch=='\n'){row++;col=1;}else col++;}
        if(separator&&ch>32)words++;
        separator=ch<=32;
    }
    if(w>=466)FMT(info,"%d sözcük   ·   %d karakter   ·   Satır %d, sütun %d",words,n,row,col);
    else FMT(info,"%d sözcük   ·   %d karakter",words,n);
    trunc_text(x,py,w-128,M12,th.faint,info);
    const char *status=changed?"Düzenleniyor":volume?fs_failed?"Kayıt hatası":fs_dirty?"Kaydediliyor":"Diske kaydedildi":"Bellekte";
    endtext(x+w,py,M12,fs_failed?th.bad:th.faint,status);
}
static void copy_selected(void){
    int a=min(doc.caret,doc.anchor),n=abs_i(doc.caret-doc.anchor);
    if(n){memcpy(clipboard,doc.text+a,n);clipboard[n]=0;clipboard_record();}
}
static void replace(const char *s){
    int n=strlen(doc.text),add=strlen(s),a=min(doc.caret,doc.anchor),b=max(doc.caret,doc.anchor);
    if(n+add-(b-a)>=LIMIT){toast(S_WARNING,"Bir not en fazla 32 KiB olabilir.");return;}
    if(!add&&a==b)return;
    checkpoint();memmove(doc.text+a+add,doc.text+b,n-b+1);memcpy(doc.text+a,s,add);
    doc.anchor=doc.caret=a+add;update();
}
static void save(void){
    if(!notes_flush())return;
    if(volume&&fs_save())toast(S_CHECK,"Not diske kaydedildi.");
    else if(!volume)toast(S_INFO,"Not geçici bellekte. Kapatınca silinecek.");
    else toast(S_WARNING,"Kayıt başarısız. Not bellekte tutuluyor.");
}
static void key(Event e){
    int k=e.key;bool shift=e.mods&MOD_SHIFT;int *pos=&doc.caret;
    if((e.mods&MOD_CTRL)&&(k==KEY_H||k==KEY_F)){open_search(k==KEY_H);return;}
    if(k==KEY_E&&(e.mods&MOD_CTRL)){if(notes_flush()&&valid(active))launch(APP_TRANSFER,active);return;}
    if(k==KEY_P&&(e.mods&MOD_CTRL)){print_note(node(active)->name,doc.text);return;}
    if(k==KEY_S&&(e.mods&MOD_CTRL)){if(shift)copy_as();else save();return;}
    if(k==KEY_G&&(e.mods&MOD_CTRL)){prompt("Satıra git","Satır numarasını gir.","1","Git",active,goto_line);return;}
    if(search.open){search_key(e);return;}
    if(k==KEY_F3){if(!*search.term)open_search(false);else seek_match(shift,true);return;}
    if(e.mods&MOD_CTRL){
        switch(k){
            case KEY_A:doc.anchor=0;*pos=strlen(doc.text);break;
            case KEY_C:copy_selected();break;
            case KEY_X:copy_selected();replace("");break;
            case KEY_V:replace(clipboard);break;
            case KEY_Z:undo(shift);break;
            case KEY_Y:undo(true);break;
            case KEY_LEFT:*pos=word_left(doc.text,*pos);if(!shift)doc.anchor=*pos;break;
            case KEY_RIGHT:*pos=word_right(doc.text,*pos);if(!shift)doc.anchor=*pos;break;
            case KEY_BACKSPACE:case KEY_DELETE:
                if(*pos==doc.anchor)doc.anchor=k==KEY_BACKSPACE?word_left(doc.text,*pos):word_right(doc.text,*pos);
                replace("");break;
            case KEY_N:new_note(FS_DOCS);break;
            case KEY_HOME:*pos=0;if(!shift)doc.anchor=*pos;break;
            case KEY_END:*pos=strlen(doc.text);if(!shift)doc.anchor=*pos;break;
        }
    }else if(k==KEY_F2)rename_file(active);
    else if(k==KEY_ENTER)replace("\n");
    else if(k==KEY_TAB)replace("    ");
    else if(k==KEY_BACKSPACE||k==KEY_DELETE){
        if(*pos==doc.anchor)doc.anchor=k==KEY_BACKSPACE?prev_char(doc.text,*pos):next_char(doc.text,*pos);
        replace("");
    }else if(k>=KEY_HOME&&k<=KEY_UP){
        wrap();int row=line_of(*pos),x=line_x(row,*pos),n=max(1,edit.h/LINE_H);
        if(k==KEY_LEFT)*pos=prev_char(doc.text,*pos);
        if(k==KEY_RIGHT)*pos=next_char(doc.text,*pos);
        if(k==KEY_UP||k==KEY_DOWN)*pos=index_at(row+(k==KEY_UP?-1:1),x);
        if(k==KEY_PGUP||k==KEY_PGDN)*pos=index_at(row+(k==KEY_PGUP?-n:n),x);
        if(k==KEY_HOME)*pos=lines[row];
        if(k==KEY_END)*pos=line_end(row);
        if(!shift)doc.anchor=*pos;
    }else if(e.ch>=32&&!(e.mods&(MOD_META|MOD_ALT))){
        char tmp[6]={0};utf8_write(tmp,e.ch);replace(tmp);
    }
    see_caret();
}
void notes_event(Event e,Hit h){
    if((e.type==EV_KEY&&e.key==KEY_O&&(e.mods&MOD_CTRL))||
       (e.type==EV_RELEASE&&e.button==1&&h.action==BROWSE)){
        if(notes_flush())picker_open(APP_NOTES,NODE_NOTE,valid(active)?node(active)->parent:FS_DOCS);
        return;
    }
    if(e.type==EV_KEY&&valid(active)){key(e);return;}
    if(e.type==EV_SCROLL){
        int n=e.scroll>0?1:-1;
        if(inside(list_area,e.x,e.y))list_top+=n;else scroll+=n*3;
        dirty=true;return;
    }
    if((e.type==EV_PRESS||e.type==EV_MOVE)&&h.action==EDIT&&valid(active)){
        search.open=false;
        int row=scroll+(e.y-edit.y)/LINE_H;
        doc.caret=index_at(row,e.x-edit.x);
        if(e.type==EV_PRESS&&!(e.mods&MOD_SHIFT))doc.anchor=doc.caret;
        see_caret();return;
    }
    if(e.type!=EV_RELEASE||e.button!=1)return;
    if(h.action>=CLOSE_FIND&&h.action<=EVERY&&search.open){find_action(h.action,h.index);return;}
    if(h.action==FIND){if(search.open){search.open=false;dirty=true;}else open_search(false);return;}
    if(h.action==UNDO||h.action==REDO)search.open=false;
    switch(h.action){
        case ITEM:load(h.index);break;
        case NEW:new_note(FS_DOCS);break;
        case RENAME:rename_file(active);break;
        case UNDO:undo(false);see_caret();break;
        case REDO:undo(true);see_caret();break;
        case REMOVE:
            if(notes_flush()&&fs_trash(active)){load(first_note());toast(S_TRASH,"Not Çöp Kutusu’na taşındı.");}break;
        case PDF:if(valid(active))print_note(node(active)->name,doc.text);break;
        case SAVE:save();break;
    }
}
