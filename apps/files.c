#include "apps.h"
#include "archive.h"
enum { NAV=1,SELECT,GO_UP,VIEW_GRID,VIEW_LIST,FOLDER_ADD,NOTE_ADD,RENAME,MOVE,PASTE,
       DELETE,RESTORE,OPEN,EMPTY,USE_DISK,TRANSFER,SCROLL,COPY_FILE,FIND,SORT,BACK,FORWARD,INFO,INSPECT,PACK_FILES,TAB_OPEN,TAB_CLOSE,TAB_ADD,ADDRESS,ADDRESS_GO,OPEN_NEW,COPY_PATH,WORD_ADD,BOOK_ADD };
enum { SORT_NAME,SORT_DATE,SORT_SIZE };
enum { FILE_PAGES=8 };
typedef struct {
    int dir,selected,anchor,scroll;
    int history[48],at,last,sort_order;
    u32 identity[48],versions[FS_MAX];
    bool grid,marked[FS_MAX],reverse,searching,all,details;
    char query[FS_NAME];
    int caret;
    u64 clicked;
} FilePage;
static FilePage pages[FILE_PAGES],last_closed;
static FilePage *page=pages;
static int active_tab,num_tabs;
static bool reopen;
static int commands[FS_MAX],copied;
static u32 command_version[FS_MAX];
static bool moving,address,path_all;
static char location[FS_PATH];
static int path_caret;
static void refresh(void);
static void cancel_drop(void);
static int ids[FS_MAX],count,columns,visible;
static Rect listing;

static void select_one(int id){
    memset(page->marked,0,sizeof page->marked);
    if(id>=0)page->marked[id]=true;
    page->selected=page->anchor=id;page->clicked=0;dirty=true;
}
static int selection(int *result){
    int k=0;
    for(int i=0;i<count;i++)if(page->marked[ids[i]]){
        if(result)result[k]=ids[i];
        k++;
    }
    return k;
}
static bool reachable(int d){
    return folder(d)&&(d==FS_TRASH||!fs_child(FS_TRASH,d));
}
static void reset_search(void){
    *page->query=0;page->searching=page->all=false;page->caret=0;page->scroll=0;
}
static void enter(int folder_id){
    int target=reachable(folder_id)?folder_id:FS_ROOT;
    if(page->history[page->at]!=target||page->identity[page->at]!=file_revision[target]){
        if(page->at==COUNT(page->history)-1){
            memmove(page->history,page->history+1,(COUNT(page->history)-1)*sizeof(int));
            memmove(page->identity,page->identity+1,(COUNT(page->identity)-1)*sizeof(u32));
            page->at--;
        }
        page->history[++page->at]=target;page->last=page->at;
        page->identity[page->at]=file_revision[target];
    }
    page->details=address=false;
    page->dir=target;reset_search();select_one(-1);
}
static void navigate(int d){
    int pos=page->at+d;
    while(pos>=0&&pos<=page->last&&(!reachable(page->history[pos])||page->identity[pos]!=file_revision[page->history[pos]]))pos+=d;
    if(pos<0||pos>page->last)return;
    page->at=pos;enter(page->history[page->at]);
}
static int page_dir(int i){
    if(i<0||i>=num_tabs)return -1;
    FilePage *p=pages+i;
    return reachable(p->dir)&&p->identity[p->at]==file_revision[p->dir]?p->dir:-1;
}
static void keep_page(void){
    if(!num_tabs)return;
    for(int i=0;i<FS_MAX;i++)if(page->marked[i])page->versions[i]=file_revision[i];
}
static void use_page(int i){
    if(i<0||i>=num_tabs)return;
    address=false;cancel_drop();inspect_open(-1);
    active_tab=i;page=pages+i;
    if(page_dir(i)<0)enter(FS_ROOT);
    for(int k=0;k<FS_MAX;k++)if(page->marked[k]&&page->versions[k]!=file_revision[k]){
        page->marked[k]=false;
        if(page->selected==k)page->selected=-1;
        if(page->anchor==k)page->anchor=-1;
    }
    page->clicked=0;refresh();dirty=true;
    logf_("Files: tab=%d of=%d dir=%d\n",i+1,num_tabs,page->dir);
}
static void switch_page(int i){
    if(i!=active_tab){keep_page();use_page(i);}
}
static void add_page(int id,bool revive){
    if(num_tabs==FILE_PAGES){toast(S_INFO,"Aynı anda sekiz klasör sekmesi açabilirsin.");return;}
    if(revive&&!reopen)return;
    keep_page();
    int i=num_tabs++;
    if(revive){pages[i]=last_closed;reopen=false;}
    else{
        pages[i]=(FilePage){.selected=-1,.anchor=-1,.grid=prefs.file_grid};
        pages[i].identity[0]=file_revision[FS_ROOT];
        page=pages+i;
        enter(id);
    }
    use_page(i);
}
static void remove_page(int i){
    if(i<0||i>=num_tabs)return;
    if(num_tabs==1){close_app(APP_FILES);return;}
    keep_page();last_closed=pages[i];reopen=true;
    memmove(pages+i,pages+i+1,(num_tabs-1-i)*sizeof(FilePage));num_tabs--;
    memset(pages+num_tabs,0,sizeof(FilePage));
    use_page(clamp(active_tab-(i<active_tab),0,num_tabs-1));
}
void files_close(void){
    address=false;cancel_drop();inspect_open(-1);
    num_tabs=active_tab=0;page=pages;reopen=false;
    memset(pages,0,sizeof pages);last_closed=(FilePage){0};
}
void files_begin(int arg){
    address=false;
    int target=reachable(arg)?arg:arg>=FS_FIRST&&node(arg)?node(arg)->parent:FS_ROOT;
    if(!reachable(target))target=FS_ROOT;
    int existing=-1;
    for(int i=0;i<num_tabs;i++)if(page_dir(i)==target&&!pages[i].searching)existing=i;
    if(existing>=0)switch_page(existing);
    else if(num_tabs<FILE_PAGES)add_page(target,false);
    else enter(target);
    inspect_open(arg);
    if(inspect_active())select_one(arg);
}
static bool folder_submit(int parent,const char *s){
    int id=fs_create(parent,NODE_FOLDER,s);
    if(id<0){modal_error("Adı kontrol et. Aynı adlı bir öğe olabilir.");return false;}
    if(parent==page->dir){reset_search();select_one(id);}
    toast(S_FOLDER,"Klasör oluşturuldu");return true;
}
void new_folder(int parent){prompt("Yeni klasör","Klasöre bir ad ver.","Yeni klasör","Oluştur",parent,folder_submit);}
static bool rename_submit(int id,const char *s){
    if(!fs_rename(id,s)){modal_error("Geçerli ve benzersiz bir ad gir.");return false;}
    return true;
}
void rename_file(int id){
    if(id<FS_FIRST||!node(id))return;
    prompt("Yeniden adlandır","Yeni bir ad yaz.",node(id)->name,"Değiştir",id,rename_submit);
}
static bool current_group(void){
    for(int i=0;i<copied;i++){
        int id=commands[i];
        if(!node(id)||fs_child(FS_TRASH,id)||file_revision[id]!=command_version[i])return false;
    }
    return true;
}
static bool queued(int id){
    for(int i=0;i<copied;i++)if(commands[i]==id)return true;
    return false;
}
static void queue(bool cut){
    if(page->dir==FS_TRASH)return;
    if(!flush_editors())return;
    int a[FS_MAX],n=selection(a);
    if(!n)return;
    for(int i=0;i<n;i++)if(a[i]<FS_FIRST){toast(S_LOCK,"Sistem klasörlerini ve hazır görselleri değiştiremezsin.");return;}
    copied=n;moving=cut;
    for(int i=0;i<n;i++){commands[i]=a[i];command_version[i]=file_revision[a[i]];}
    clipboard_files(commands,command_version,copied);
    toast(S_COPY,cut?"Taşımak için hedefte Ctrl + V kullan.":"Kopyalamak için hedefte Ctrl + V kullan.");
}
static void paste(void){
    if(!copied||page->dir==FS_TRASH)return;
    if(!current_group()){copied=0;toast(S_WARNING,"Kaynak değişti. Öğeleri yeniden seç.");return;}
    int out[FS_MAX];
    const char *why=fs_batch(commands,copied,page->dir,moving,out);
    if(why){toast(S_WARNING,why);return;}
    select_one(out[0]);reset_search();
    for(int i=1;i<copied;i++)page->marked[out[i]]=true;
    char s[70];FMT(s,"%d öğe %s",copied,moving?"taşındı":"kopyalandı");
    if(moving)copied=0;
    toast(S_FOLDER,s);
}
void files_forget_copy(void){
    copied=0;moving=false;
    secure_erase(commands,sizeof commands);secure_erase(command_version,sizeof command_version);
}
bool files_can_type(void){return address||page->searching;}
void files_history(const FileRef *items,int count,bool paste_now){
    if(count<1||count>FS_MAX)return;
    files_forget_copy();
    for(int i=0;i<count;i++){
        commands[i]=items[i].id;
        command_version[i]=items[i].revision;
    }
    copied=count;
    if(paste_now&&!files_can_type()&&page->dir!=FS_TRASH)paste();
    else toast(S_COPY,"Dosyalar’da hedefi seçip Ctrl + V ile kopyala.");
}

static bool purge(int whole,const char *s){
    (void)s;
    for(int j=FS_FIRST;j<FS_MAX;j++){
        Node *n=node(j);
        if(n&&n->parent==FS_TRASH&&(whole||page->marked[j]))fs_remove(j);
    }
    if(!current_group())copied=0;
    select_one(-1);return true;
}
static int collect(int *items){
    int n=selection(items),k=0;
    for(int i=0;i<n;i++){
        int id=items[i];
        if(id<FS_FIRST)continue;
        int p=node(id)->parent;
        while(p&&!page->marked[p])p=node(p)->parent;
        if(!p||p<FS_FIRST)items[k++]=id;
    }
    return k;
}
static void delete_item(void){
    int items[FS_MAX];int n=collect(items);
    if(!n)return;
    if(page->dir==FS_TRASH){
        confirm_action("Kalıcı olarak sil","Seçili öğeler ve varsa içindeki dosyalar silinecek. Bu işlem geri alınamaz.","Sil",0,purge);
    }else{
        for(int i=0;i<n;i++)if(!editors_allow_trash(items[i]))return;
        int ok=0;
        for(int i=0;i<n;i++)if(fs_trash(items[i]))ok++;
        logf_("Files: trash count=%d\n",ok);
        if(!current_group())copied=0;
        select_one(-1);toast(S_TRASH,"Çöp Kutusu’na taşındı");
    }
}
static void restore_item(void){
    if(page->dir!=FS_TRASH)return;
    int items[FS_MAX];int n=selection(items),ok=0;
    for(int i=0;i<n;i++)if(fs_restore(items[i]))ok++;
    if(ok){select_one(-1);toast(S_UNDO,"Öğeler geri yüklendi");}
    logf_("Files: restore count=%d\n",ok);
}
static void show_item(int id){
    if(!node(id))return;
    if(page->dir==FS_TRASH)restore_item();
    else if(folder(id))enter(id);
    else view_file(id);
}
static int compare(int i,int j){
    Node *a=node(i),*b=node(j);
    if(folder(i)!=folder(j))return folder(i)?-1:1;
    int d=0;
    if(page->sort_order==SORT_SIZE)d=(a->len>b->len)-(a->len<b->len);
    if(page->sort_order==SORT_DATE){
        Date x=a->modified,y=b->modified;
#define CM(field) if(!d)d=(x.field>y.field)-(x.field<y.field)
        CM(year);CM(month);CM(day);CM(hour);CM(minute);CM(second);
#undef CM
    }
    const char *s=a->name,*t=b->name;
    while(!d&&*s&&*t)d=(int)lower_ch(utf8_next(&s))-(int)lower_ch(utf8_next(&t));
    if(!d)d=!!*s-!!*t;
    if(!d)d=i-j;
    return page->reverse?-d:d;
}
static bool matches(int i){
    Node *n=node(i);
    if(!n||i==FS_TRASH||i==page->dir)return false;
    if(!*page->query)return n->parent==page->dir;
    if(page->dir==FS_TRASH){if(n->parent!=page->dir)return false;}
    else if(!fs_child(page->dir,i)||fs_child(FS_TRASH,i))return false;
    return search_match(n->name,page->query);
}
static void refresh(void){
    if(!reachable(page->dir)||page->identity[page->at]!=file_revision[page->dir])enter(FS_ROOT);
    count=0;
    for(int i=1;i<FS_MAX;i++){
        if(!matches(i)){page->marked[i]=false;continue;}
        int low=0,high=count;
        while(low<high){int mid=(low+high)/2;if(compare(ids[mid],i)<0)low=mid+1;else high=mid;}
        memmove(ids+low+1,ids+low,(count-low)*sizeof(int));ids[low]=i;count++;
    }
    if(!matches(page->selected))page->selected=-1;
    if(!matches(page->anchor))page->anchor=-1;
}
static void sidebar(Rect r){
    int x=r.x+13,y=r.y+17;
    Rect prev=clip;clip=intersect(clip,r);
    rounded(box(r.x,r.y-22,r.w+22,r.h+22),18,th.sidebar,65);clip=prev;
    Rect user=box(x,y,r.w-26,43);
    avatar(user.x+19,cy(user),18,prefs.name);
    trunc_text(user.x+47,cy(user)-10,user.w-47,B14,th.ink,prefs.name);
    text(user.x+47,cy(user)+10,M12,th.faint,volume?"Yerel profil":"Geçici oturum");
    const char *names[]={"Ana Klasör","Masaüstü","Belgeler","Resimler","Müzik","Çöp Kutusu"};
    int icons[]={S_HOME,S_MONITOR,S_FILE,S_IMAGE,S_MUSIC,S_TRASH};
    int places[]={FS_ROOT,FS_DESK,FS_DOCS,FS_PICTURES,FS_MUSIC,FS_TRASH};
    int step=min(42,(r.h-160)/6);step=max(30,step);
    y+=59;
    for(int i=0;i<6;i++){
        int row_at=y+i*step+(i==5?8:0);int k=places[i];
        sidebar_row(box(x,row_at,r.w-26,step-2),NAV,k,icons[i],names[i],page->dir==k);
    }
    Rect space=box(x,bottom(r)-67,r.w-26,55);
    if(is_hot(USE_DISK,0))rounded(space,9,th.hover,255);
    symbol(S_DISK,x+8,space.y+7,18,th.subtle);
    text(x+34,space.y+16,M13,th.subtle,volume?"Pruva Diski":"Bellek");
    Rect bar=box(x+10,space.y+34,space.w-20,6);rounded(bar,3,th.line,255);
    bar.w=max(fs_used()?4:0,(int)((u64)bar.w*fs_used()/fs_capacity()));rounded(bar,3,th.accent,255);hit(space,USE_DISK,0);
}
static void modified(Node *n,char *out,int cap){
    Date d=n->modified;
    if(!d.year)strcopy(out,"—",cap);
    else fmt(out,cap,"%02d.%02d.%04d  %02d:%02d",d.day,d.month,d.year,d.hour,d.minute);
}
static int entry_glyph(Node *n){
    switch(n->type){
        case NODE_FOLDER:return S_FOLDER;
        case NODE_PICTURE:case NODE_WALL:return S_IMAGE;
        case NODE_SONG:case NODE_AUDIO:return S_MUSIC;
        case NODE_PROGRAM:return S_CODE;
        case NODE_BOOK:case NODE_TABLE:return S_TABLE;
        case NODE_PDF:return S_PAPER;
        case NODE_WORD:return S_WRITER;
        case NODE_ICAL:return S_CALENDAR;
        case NODE_VIDEO:return S_MOVIE;
        case NODE_ARCHIVE:return S_ARCHIVE;
        default:return S_FILE;
    }
}
static void entry(Rect r,int id){
    Node *n=node(id);
    bool sel=page->marked[id],hot=is_hot(SELECT,id);
    if(sel||hot)rounded(r,page->grid?9:6,sel?th.selected:th.hover,255);
    if(sel&&page->selected==id)border(r,page->grid?9:6,th.accent,104);
    bool wall=n->type==NODE_WALL,pending=queued(id)&&moving;
    char desc[50];file_label(id,desc,sizeof desc);
    if(page->grid){
        int mid=cx(r),y=r.y+6;
        if(wall)picture(box(mid-36,y+4,72,46),6,n->tag?W_GECE:W_PRUVA);
        else app_icon(file_icon(id),mid-25,y,50);
        int len=min(r.w-14,tw(M14,n->name));
        trunc_text(mid-len/2,y+67,r.w-14,M14,th.ink,n->name);
        center(mid,y+89,M12,th.faint,pending?"Kesildi":desc);
    }else{
        if(wall)picture(box(r.x+11,cy(r)-9,26,18),4,n->tag?W_GECE:W_PRUVA);
        else symbol(entry_glyph(n),r.x+11,cy(r)-10,20,folder(id)?th.accent:th.subtle);
        int namew=r.w-(r.w>=515?327:153);
        if(*page->query){
            trunc_text(r.x+44,cy(r)-8,namew,M14,pending?th.faint:th.ink,n->name);
            trunc_text(r.x+44,cy(r)+10,namew,M12,th.subtle,node(n->parent)->name);
        }else trunc_text(r.x+44,cy(r),namew,M14,pending?th.faint:th.ink,n->name);
        if(r.w>=515){
            char date[52];modified(n,date,sizeof date);
            text(right(r)-265,cy(r),M13,th.subtle,date);
        }
        endtext(right(r)-13,cy(r),M13,th.subtle,pending?"Kesildi":desc);
    }
    tip(r,SELECT,id,n->name);
}
static void sort_title(Rect r,int code,const char *s){
    if(is_hot(SORT,code))rounded(r,5,th.hover,244);
    int x=r.x+9;
    text(x,cy(r),B12,th.subtle,s);
    if(page->sort_order==code)symbol(page->reverse?S_DOWN:S_UP,x+tw(B12,s)+6,cy(r)-7,14,th.subtle);
    tip(r,SORT,code,"Sıralamayı değiştir");
}
static void search_draw(Rect r){
    card(r,8);border(r,8,th.accent,223);
    symbol(S_SEARCH,r.x+9,cy(r)-9,18,th.subtle);
    Rect old=clip;clip=intersect(clip,box(r.x+34,r.y,r.w-72,r.h));
    int mark=twn(M14,page->query,page->caret);
    int x=r.x+34-max(0,mark-r.w+79);
    if(!*page->query)text(x,cy(r),M14,th.faint,page->dir==FS_TRASH?"Çöp Kutusu’nda ara":"Bu klasörde ve alt klasörlerde ara");
    if(page->all&&*page->query)rounded(box(x,cy(r)-11,tw(M14,page->query)+2,23),4,th.accent,65);
    text(x,cy(r),M14,th.ink,page->query);
    if(!page->all)fill(box(x+mark,cy(r)-9,2,18),th.accent,255);
    clip=old;
    tool(box(right(r)-34,r.y+2,32,r.h-4),FIND,0,S_CLOSE,"Aramayı kapat",false);
}
static void info_draw(Rect r){
    Node *n=node(page->selected);
    int x=r.x+13,w=r.w-26,y=r.y+12;
    app_icon(file_icon(page->selected),x,y,47);
    trunc_text(x+61,y+15,w-112,B17,th.ink,n->name);
    char val[80];file_label(page->selected,val,sizeof val);
    text(x+61,y+38,M13,th.subtle,val);
    tool(box(right(r)-48,y,34,35),INFO,0,S_CLOSE,"Ayrıntıları kapat",false);
    y+=75;
    const char *types[]={"","Klasör","Metin","Görüntü","Sistem görseli","Pruva MIDI","Ses","Pruva uygulaması","Veri dosyası","Tablo","ZIP arşivi","AVI videosu","PDF belgesi","Yazı belgesi","Çalışma kitabı","Takvim dosyası"};
    const char *fields[]={"Tür","Klasör","Son değişiklik","İçerik"};
    char m[52],value[88];modified(n,m,sizeof m);
    if(folder(page->selected)){
        int files=0,sub=0;u64 bytes=0;
        for(int i=FS_FIRST;i<FS_MAX;i++)if(i!=page->selected&&node(i)&&fs_child(page->selected,i)){
            if(folder(i))sub++;else files++;
            bytes+=node(i)->len;
        }
        FMT(value,"%d klasör, %d dosya  ·  %lu B",sub,files,bytes);
    }else FMT(value,"%u bayt",n->len);
    const char *values[]={n->type<COUNT(types)?types[n->type]:"Dosya",node(n->parent)->name,m,value};
    int step=clamp((r.h-86)/4,32,48);
    for(int i=0;i<4;i++){
        fill(box(x,y,w,1),th.line,255);
        text(x,y+step/2,M13,th.subtle,fields[i]);
        trunc_text(x+134,y+step/2,w-135,M14,th.ink,values[i]);
        y+=step;
    }
}
static void tabs(Rect strip){
    int max_tabs=clamp((strip.w-44)/117,2,FILE_PAGES);
    int shown=min(num_tabs,max_tabs),first=clamp(active_tab-shown/2,0,num_tabs-shown);
    int pitch=(strip.w-40)/shown;
    for(int i=0;i<shown;i++){
        int id=first+i,n=page_dir(id);
        Rect b=box(strip.x+i*pitch,strip.y,pitch-5,strip.h);
        bool active=id==active_tab;
        if(active)liquid_control(b,16,false);
        else if(is_hot(TAB_OPEN,id)||is_hot(TAB_CLOSE,id))rounded(b,15,th.hover,188);
        const char *label=pages[id].searching?"Arama":n>=0?node(n)->name:"Ana Klasör";
        symbol(pages[id].searching?S_SEARCH:n==FS_TRASH?S_TRASH:S_FOLDER,b.x+10,cy(b)-8,16,active&&!th.dark?th.accent:th.subtle);
        trunc_text(b.x+32,cy(b),b.w-62,active?B13:M13,active?th.ink:th.subtle,label);
        tip(b,TAB_OPEN,id,label);
        tool(box(right(b)-28,cy(b)-13,26,26),TAB_CLOSE,id,S_CLOSE,"Sekmeyi kapat · Ctrl + W",false);
    }
    tool(box(right(strip)-37,strip.y,36,strip.h),TAB_ADD,0,S_PLUS,"Yeni sekme · Ctrl + T",false);
}
static void address_begin(void){
    if(!fs_path(page->dir,location,sizeof location))COPY(location,"/");
    path_caret=strlen(location);path_all=address=true;dirty=true;
}
static void address_go(void){
    int id=fs_resolve(page->dir,location);
    if(id<0||(id!=FS_TRASH&&fs_child(FS_TRASH,id))){
        toast(S_WARNING,"Yol bulunamadı. Klasör adını kontrol et.");return;
    }
    logf_("Files: location id=%d folder=%d\n",id,folder(id));
    address=false;
    if(folder(id))enter(id);
    else{enter(node(id)->parent);select_one(id);view_file(id);}
}
static void address_complete(void){
    int i=strlen(location);
    while(i&&location[i-1]!='/')i--;
    char before=location[i];location[i]=0;
    int parent=fs_resolve(page->dir,location);
    location[i]=before;
    if(!reachable(parent))return;
    int match=-1;
    for(int j=1;j<FS_MAX;j++)if(node(j)&&node(j)->parent==parent){
        const char *name=node(j)->name,*pattern=location+i;
        bool good=true;
        while(*pattern){
            if(!*name||lower_ch(utf8_next(&pattern))!=lower_ch(utf8_next(&name))){good=false;break;}
        }
        if(good){
            if(match>=0){toast(S_FOLDER,"Birden fazla eşleşme var. Birkaç harf daha yaz.");return;}
            match=j;
        }
    }
    if(match<0||i+strlen(node(match)->name)+2>=sizeof location)return;
    location[i]=0;CAT(location,node(match)->name);
    if(folder(match))CAT(location,"/");
    path_caret=strlen(location);path_all=false;
}
static void address_draw(Rect r){
    rounded(r,16,th.field,252);border(r,16,th.accent,217);
    symbol(S_FOLDER,r.x+10,cy(r)-9,18,th.subtle);
    Rect old=clip;clip=intersect(clip,box(r.x+35,r.y,r.w-112,r.h));
    int mark=twn(M14,location,path_caret);
    int x=r.x+35-max(0,mark-r.w+123);
    if(path_all&&*location)rounded(box(x,cy(r)-11,tw(M14,location)+2,23),4,th.accent,65);
    text(x,cy(r),M14,th.ink,location);
    if(!path_all)fill(box(x+mark,cy(r)-9,2,18),th.accent,255);
    clip=old;
    hit(r,ADDRESS,1);
    tool(box(right(r)-70,r.y+2,32,r.h-4),ADDRESS_GO,0,S_RIGHT,"Git · Enter",false);
    tool(box(right(r)-35,r.y+2,32,r.h-4),ADDRESS,2,S_CLOSE,"Kapat · Esc",false);
}
static void click_title(Rect r){
    int x=r.x,end=right(r),y=r.y;
    if(address){address_draw(r);return;}
    if(page->searching){search_draw(r);return;}
    if(page->at)tool(box(x,y,31,35),BACK,0,S_LEFT,"Geri · Alt + Sol",false);
    if(page->at<page->last)tool(box(x+(page->at?32:0),y,31,35),FORWARD,0,S_RIGHT,"İleri · Alt + Sağ",false);
    int left=x+(page->at?32:0)+(page->at<page->last?32:0);
    if(page->dir){tool(box(left,y,31,35),GO_UP,0,S_UP,"Üst klasör",false);left+=34;}
    int tools=(page->dir==FS_TRASH?3:5)+(copied&&page->dir!=FS_TRASH);
    if(num_tabs==1&&r.w-35*tools>200){
        tool(box(end-35*tools-32,y,32,35),TAB_ADD,0,S_PLUS,"Yeni sekme · Ctrl + T",false);tools++;
    }
    Rect path=box(left,y,end-left-35*tools-4,r.h);
    if(is_hot(ADDRESS,0))rounded(path,14,th.hover,160);
    trunc_text(left+4,y+18,path.w-7,B18,th.ink,node(page->dir)->name);
    tip(path,ADDRESS,0,"Konumu düzenle · Ctrl + L");
    tool(box(end-33,y,33,35),VIEW_LIST,0,S_LIST,"Liste",!page->grid);
    tool(box(end-68,y,33,35),VIEW_GRID,0,S_GRID,"Izgara",page->grid);
    tool(box(end-103,y,33,35),FIND,0,S_SEARCH,"Ara · Ctrl + F",false);
    if(page->dir!=FS_TRASH){
        tool(box(end-138,y,33,35),NOTE_ADD,0,S_NOTE,"Yeni not · Ctrl + N",false);
        tool(box(end-173,y,33,35),FOLDER_ADD,0,S_NEWFOLDER,"Yeni klasör · Ctrl + Shift + N",false);
        if(copied)tool(box(end-208,y,33,35),PASTE,0,S_DOWNLOAD,"Yapıştır · Ctrl + V",true);
    }
}
static void footer(Rect r){
    int x=r.x,end=right(r),by=r.y,w=r.w,n=selection(NULL);
    fill(box(x,by-8,w,1),th.line,255);
    char info[68];
    if(n){
        FMT(info,"%d seçili",n);
        int available=page->dir==FS_TRASH?230:page->selected>=FS_FIRST||n>1?352:128;
        trunc_text(x+3,by+18,w-available-10,M13,th.subtle,info);
        if(page->dir==FS_TRASH){
            btn(box(end-223,by,122,36),RESTORE,0,"Geri yükle",S_UNDO,false,false);
            btn(box(end-92,by,92,36),DELETE,0,"Sil",S_TRASH,false,false);
        }else{
            int p=end;
            if(n==1){
                btn(box(end-85,by,85,36),OPEN,0,"Aç",S_RIGHT,false,false);p-=90;
                tool(box(p-34,by,34,36),INFO,0,S_INFO,"Ayrıntılar · Alt + Enter",page->details);p-=37;
            }
            if(page->selected>=FS_FIRST||n>1){
                if(n==1){tool(box(p-34,by,34,36),RENAME,0,S_PEN,"Yeniden adlandır · F2",false);p-=37;}
                if(n==1&&!folder(page->selected)){tool(box(p-34,by,34,36),INSPECT,0,S_CODE,"Dosyayı incele · F3",false);p-=37;}
                tool(box(p-34,by,34,36),MOVE,0,S_CUT,"Kes · Ctrl + X",false);p-=37;
                tool(box(p-34,by,34,36),COPY_FILE,0,S_COPY,"Kopyala · Ctrl + C",false);p-=37;
                tool(box(p-34,by,34,36),PACK_FILES,0,S_ARCHIVE,"ZIP oluştur · Ctrl + Shift + Z",false);p-=37;
                tool(box(p-34,by,34,36),DELETE,0,S_TRASH,"Çöpe taşı · Delete",false);
            }
        }
    }else{
        FMT(info,*page->query?"%d sonuç":"%d öğe",count);text(x+4,by+18,M13,th.subtle,info);
        if(page->dir==FS_TRASH&&count)btn(box(end-194,by,194,36),EMPTY,0,"Çöp Kutusu’nu boşalt",S_TRASH,false,false);
        else if(copied&&page->dir!=FS_TRASH){
            FMT(info,"%d öğeyi %s",copied,moving?"taşı":"kopyala");
            btn(box(end-173,by,173,36),PASTE,0,info,S_DOWNLOAD,false,false);
        }else btn(box(end-130,by,130,36),TRANSFER,0,"Aktarım",S_DOWNLOAD,false,false);
    }
}
void files_draw(Rect r){
    if(inspect_active()){window_paper(r,0);inspect_draw(r);return;}
    refresh();int side=r.w>=760?201:163;
    window_paper(r,side);
    sidebar(box(r.x,r.y,side,r.h));
    int x=r.x+side+16,w=r.w-side-32,y=r.y+12;
    int extra=num_tabs>1?45:0;
    if(extra){tabs(box(x,y,w,35));y+=extra;}
    click_title(box(x,y,w,36));
    fill(box(x,y+47,w,1),th.line,255);
    listing=box(x,y+54,w,r.h-130-extra);
    if(!node(page->selected)||selection(NULL)!=1)page->details=false;
    if(!page->grid&&!page->details){
        int s=w-7;
        sort_title(box(x,listing.y,s-(s>=515?278:114),29),SORT_NAME,"Ad");
        if(s>=515)sort_title(box(x+s-276,listing.y,165,29),SORT_DATE,"Değişiklik");
        sort_title(box(x+s-110,listing.y,110,29),SORT_SIZE,"Boyut");
        listing.y+=32;listing.h-=32;
    }
    columns=page->grid?max(2,w/125):1;
    int cellh=page->grid?113:*page->query?49:42,cellw=(w-6)/columns;
    visible=max(1,listing.h/cellh);
    int total=(count+columns-1)/columns;
    page->scroll=clamp(page->scroll,0,max(0,total-visible));
    Rect old=clip;clip=intersect(clip,listing);
    if(page->details)info_draw(listing);
    else{
        for(int i=0,k=page->scroll*columns;k<count;i++,k++){
            int py=listing.y+(i/columns)*cellh;if(py>=bottom(listing))break;
            entry(box(x+i%columns*cellw,py,cellw-2,cellh-2),ids[k]);
        }
        if(!count){
            symbol(*page->query?S_SEARCH:page->dir==FS_TRASH?S_TRASH:S_FOLDER,cx(listing)-20,cy(listing)-48,40,th.faint);
            center(cx(listing),cy(listing)+17,B16,th.subtle,*page->query?"Sonuç bulunamadı":page->dir==FS_TRASH?"Çöp Kutusu boş":"Klasör boş");
        }
        if(total>visible){
            int h=max(20,listing.h*visible/total);
            rounded(box(right(listing)-5,listing.y+(listing.h-h)*page->scroll/(total-visible),5,h),2,th.faint,153);
            hit(box(right(listing)-9,listing.y,9,listing.h),SCROLL,h);
        }
    }
    clip=old;
    footer(box(x,bottom(r)-51,w,36));
}
static int position(int id){
    for(int i=0;i<count;i++)if(ids[i]==id)return i;
    return -1;
}
static void pick(int id,int mods){
    int pos=position(id),start=position(page->anchor);
    page->details=false;
    if(pos<0)return;
    if((mods&MOD_SHIFT)&&start>=0){
        if(!(mods&MOD_CTRL))memset(page->marked,0,sizeof page->marked);
        for(int i=min(start,pos);i<=max(start,pos);i++)if(ids[i]>=FS_FIRST)page->marked[ids[i]]=true;
        page->selected=id;
    }else if((mods&MOD_CTRL)&&id>=FS_FIRST){
        for(int i=0;i<FS_FIRST;i++)page->marked[i]=false;
        page->marked[id]=!page->marked[id];page->anchor=id;
        page->selected=page->marked[id]?id:-1;
    }else select_one(id);
    if(page->selected<FS_FIRST&&(mods&(MOD_CTRL|MOD_SHIFT))){
        page->selected=-1;
        for(int i=0;i<count;i++)if(page->marked[ids[i]]){page->selected=ids[i];break;}
    }
    int row=pos/columns;
    page->scroll=clamp(page->scroll,row-visible+1,row);
    dirty=true;
}
/* A transient menu retains only an immutable command list. The active
 * selection and its revision are checked again before applying a command. */
typedef struct {int command,icon;const char *label;} Item;
static struct {
    Item items[12];
    Rect r;
    int n,chosen,who;
    u32 revision;
} menu;
static void menu_add(int command,int icon,const char *label){
    if(menu.n<COUNT(menu.items))menu.items[menu.n++]=(Item){command,icon,label};
}
static void show_menu(int id,int x,int y){
    if(id<0)select_one(-1);
    else if(!page->marked[id])select_one(id);
    menu.n=0;menu.chosen=0;menu.who=id;menu.revision=id>=0?file_revision[id]:0;
    int n=selection(NULL);
    if(n){
        if(page->dir==FS_TRASH){
            menu_add(RESTORE,S_UNDO,"Geri yükle");
            menu_add(DELETE,S_TRASH,"Kalıcı olarak sil");
        }else{
            if(n==1){
                menu_add(OPEN,S_ARROW,"Aç");
                if(folder(id))menu_add(OPEN_NEW,S_PLUS,"Yeni sekmede aç");
            }
            if(id>=FS_FIRST){
                menu_add(COPY_FILE,S_COPY,"Kopyala");
                menu_add(MOVE,S_CUT,"Kes");
                if(n==1)menu_add(RENAME,S_PEN,"Yeniden adlandır");
                menu_add(PACK_FILES,S_ARCHIVE,"ZIP oluştur");
                menu_add(DELETE,S_TRASH,"Çöpe taşı");
            }
            if(n==1){
                menu_add(COPY_PATH,S_LIST,"Yolu kopyala");
                if(!folder(id)&&id>=FS_FIRST)menu_add(INSPECT,S_CODE,"İncele");
                menu_add(INFO,S_INFO,"Ayrıntılar");
            }
        }
    }else{
        if(page->dir!=FS_TRASH){
            menu_add(FOLDER_ADD,S_NEWFOLDER,"Yeni klasör");
            menu_add(NOTE_ADD,S_NOTE,"Yeni not");
            menu_add(WORD_ADD,S_PEN,"Yeni belge");
            menu_add(BOOK_ADD,S_TABLE,"Yeni tablo");
            if(copied)menu_add(PASTE,S_DOWNLOAD,"Yapıştır");
        }
        menu_add(TAB_ADD,S_PLUS,"Yeni sekme");
        menu_add(ADDRESS,S_FOLDER,"Yola git");
        menu_add(FIND,S_SEARCH,"Burada ara");
    }
    int height=menu.n*38+20;
    menu.r=box(clamp(x,8,sw-249),clamp(y,TOPBAR+4,desk_bottom()-height),240,height);
    set_popup(POP_FILE);
}
void files_menu_draw(void){
    owner=OWNER_POP;
    panel(menu.r,20,true);hit(menu.r,ACTION_BODY,0);
    for(int i=0;i<menu.n;i++){
        Item item=menu.items[i];
        Rect r=box(menu.r.x+9,menu.r.y+10+i*38,menu.r.w-18,36);
        sidebar_row(r,item.command,i,item.icon,item.label,menu.chosen==i);
    }
}
void files_menu_input(Event e,Hit h){
    if(e.type==EV_KEY){
        if(e.key==KEY_ESC){set_popup(0);return;}
        if(e.key==KEY_UP||e.key==KEY_DOWN||e.key==KEY_TAB){
            bool back=e.key==KEY_UP||(e.key==KEY_TAB&&(e.mods&MOD_SHIFT));
            menu.chosen=(menu.chosen+(back?menu.n-1:1))%max(1,menu.n);dirty=true;return;
        }
        if(e.key!=KEY_ENTER&&e.key!=KEY_SPACE)return;
    }else{
        if(h.action<=0)return;
        if(e.type==EV_MOVE&&h.index!=menu.chosen){menu.chosen=h.index;dirty=true;}
        if(e.type!=EV_RELEASE||e.button!=1)return;
        menu.chosen=h.index;
    }
    set_popup(0);
    if(menu.chosen<0||menu.chosen>=menu.n)return;
    if(menu.who>=0&&(!node(menu.who)||file_revision[menu.who]!=menu.revision)){
        toast(S_WARNING,"Dosya değişti. Yeniden seç.");return;
    }
    files_event((Event){.type=EV_RELEASE,.button=1},(Hit){.owner=APP_FILES,.action=menu.items[menu.chosen].command});
}
static int keyboard(Event e){
    bool ctrl=e.mods&MOD_CTRL,alt=e.mods&MOD_ALT;
    int k=e.key;
    if(ctrl&&k==KEY_T){add_page(page->dir,!!(e.mods&MOD_SHIFT));return 0;}
    if(ctrl&&k==KEY_W){remove_page(active_tab);return 0;}
    if(ctrl&&k==KEY_TAB){switch_page((active_tab+(e.mods&MOD_SHIFT?num_tabs-1:1))%num_tabs);return 0;}
    if(ctrl&&k==KEY_L){address_begin();return 0;}
    if(address){
        if(k==KEY_ESC)address=false;
        else if(k==KEY_ENTER)address_go();
        else if(k==KEY_TAB)address_complete();
        else edit_line(e,location,sizeof location,&path_caret,&path_all);
        dirty=true;return 0;
    }
    if(k==KEY_F10&&(e.mods&MOD_SHIFT)){
        show_menu(page->selected,cx(listing),cy(listing)-90);return 0;
    }
    if(ctrl&&(e.mods&MOD_SHIFT)&&k==KEY_C)return COPY_PATH;
    if(ctrl&&k==KEY_ENTER&&reachable(page->selected)){add_page(page->selected,false);return 0;}
    if(k==KEY_F&&ctrl)return FIND;
    if(k==KEY_Z&&ctrl&&(e.mods&MOD_SHIFT))return PACK_FILES;
    if(k==KEY_BROWSER_BACK||(alt&&k==KEY_LEFT))return BACK;
    if(k==KEY_BROWSER_FORWARD||(alt&&k==KEY_RIGHT))return FORWARD;
    if(alt&&k==KEY_UP)return GO_UP;
    if(k==KEY_ESC){
        if(page->details)page->details=false;
        else if(page->searching){reset_search();select_one(-1);}
        else{select_one(-1);copied=0;}
        dirty=true;return 0;
    }
    if(k==KEY_ENTER)return alt?INFO:OPEN;
    if(k==KEY_F2)return RENAME;
    if(k==KEY_F3)return INSPECT;
    if(page->searching&&k!=KEY_UP&&k!=KEY_DOWN&&edit_line(e,page->query,sizeof page->query,&page->caret,&page->all)){
        page->scroll=0;select_one(-1);refresh();
        if(count)select_one(ids[0]);
        return 0;
    }
    if(k==KEY_BACKSPACE)return GO_UP;
    if(k==KEY_DELETE)return DELETE;
    if(ctrl){
        if(k==KEY_A){
            select_one(-1);
            for(int i=0;i<count;i++)if(ids[i]>=FS_FIRST){page->marked[ids[i]]=true;if(page->selected<0)page->selected=page->anchor=ids[i];}
            return 0;
        }
        if(k==KEY_N)return e.mods&MOD_SHIFT?FOLDER_ADD:NOTE_ADD;
        if(k==KEY_X)return MOVE;
        if(k==KEY_C)return COPY_FILE;
        if(k==KEY_V)return PASTE;
        if(k==KEY_I)return INFO;
        if(k==KEY_1)return VIEW_LIST;
        if(k==KEY_2)return VIEW_GRID;
    }
    if(((k>=KEY_RIGHT&&k<=KEY_UP)||k==KEY_HOME||k==KEY_END||k==KEY_PGUP||k==KEY_PGDN)&&count){
        int pos=position(page->selected);
        int delta=k==KEY_LEFT?-1:k==KEY_RIGHT?1:k==KEY_UP?-columns:k==KEY_DOWN?columns:
            k==KEY_PGUP?-columns*visible:columns*visible;
        pos=k==KEY_HOME?0:k==KEY_END?count-1:pos<0?0:clamp(pos+delta,0,count-1);
        pick(ids[pos],e.mods);
    }
    return 0;
}
static struct {
    bool held,active,copy,cancelled;
    int x,y,item,n,items[FS_MAX];
    u32 version[FS_MAX];
} drop;
static void cancel_drop(void){memset(&drop,0,sizeof drop);}
static void grab(Event e,Hit h){
    cancel_drop();
    if(h.action!=SELECT||e.button!=1||page->dir==FS_TRASH||h.index<FS_FIRST||!node(h.index))return;
    drop.item=h.index;drop.x=e.x;drop.y=e.y;
    drop.held=true;
}
static void dragging(Event e){
    if(!drop.held||drop.cancelled)return;
    if(!drop.active){
        if(abs_i(e.x-drop.x)<6&&abs_i(e.y-drop.y)<6)return;
        if(!flush_editors()||!node(drop.item)){drop.cancelled=true;return;}
        if(!page->marked[drop.item])select_one(drop.item);
        drop.n=selection(drop.items);
        if(!drop.n){drop.cancelled=true;return;}
        for(int i=0;i<drop.n;i++)drop.version[i]=file_revision[drop.items[i]];
        drop.active=true;page->clicked=0;
    }
    drop.copy=!!(e.mods&MOD_CTRL);
    dirty=true;
}
static int destination(Hit h){
    if(foreground()!=APP_FILES||popup||modal_open||inspect_active())return -1;
    int id=-1;
    if(h.owner==OWNER_DESKTOP&&h.action==ACTION_BODY)id=FS_DESK;
    if(h.owner==APP_FILES){
        if(h.action==NAV||h.action==SELECT)id=h.index;
        if(h.action==TAB_OPEN)id=page_dir(h.index);
        if(h.action==GO_UP&&node(page->dir))id=node(page->dir)->parent;
    }
    if(!reachable(id)||id==FS_TRASH)return -1;
    bool changed=false;
    for(int i=0;i<drop.n;i++){
        int src=drop.items[i];
        if(src<FS_FIRST||!node(src)||fs_child(src,id)||fs_child(FS_TRASH,src)||
                file_revision[src]!=drop.version[i])return -1;
        if(node(src)->parent!=id)changed=true;
    }
    return changed||drop.copy?id:-1;
}
void files_drag_draw(void){
    if(!drop.active||drop.cancelled||popup||modal_open||foreground()!=APP_FILES)return;
    Hit h=find_hit(pointer_x,pointer_y);
    int dest=destination(h);
    bool enabled=dest>=0;
    if(enabled&&h.owner==APP_FILES){
        rounded(h.r,12,th.accent,39);
        border(h.r,12,th.accent,229);
    }
    int x=clamp(pointer_x+14,8,sw-260),y=clamp(pointer_y+14,TOPBAR+6,sh-74);
    Rect r=box(x,y,252,64);
    shadow(r,23,15,79);frosted(r,23,0x081825,184);
    app_icon(file_icon(drop.items[0]),x+13,y+13,38);
    char info[85];
    FMT(info,"%d öğe  ·  %s",drop.n,enabled?drop.copy?"Kopyala":"Taşı":"Hedef seç");
    text(x+64,y+21,B14,WHITE,info);
    trunc_text(x+64,y+43,170,M13,0xccdceb,enabled?node(dest)->name:"Ctrl ile kopyala");
}
bool files_release(Event e){
    if(!drop.held||e.button!=1)return false;
    bool handled=drop.active||drop.cancelled;
    if(drop.active&&!drop.cancelled){
        drop.copy=!!(e.mods&MOD_CTRL);
        Hit h=find_hit(e.x,e.y);
        int target=destination(h);
        if(target>=0){
            int result[FS_MAX];
            const char *why=fs_batch(drop.items,drop.n,target,!drop.copy,result);
            if(why)toast(S_WARNING,why);
            else{
                char line[161];
                FMT(line,"%d öğe %s   ·   %s",drop.n,drop.copy?"kopyalandı":"taşındı",node(target)->name);
                toast(S_FOLDER,line);
                if(!drop.copy)select_one(-1);
                if(h.owner==APP_FILES&&h.action==TAB_OPEN&&h.index>=0&&h.index<num_tabs){
                    FilePage *to=pages+h.index;
                    memset(to->marked,0,sizeof to->marked);
                    to->selected=to->anchor=result[0];to->details=false;to->scroll=0;
                    for(int i=0;i<drop.n;i++){
                        to->marked[result[i]]=true;
                        to->versions[result[i]]=file_revision[result[i]];
                    }
                }
                dirty=true;
            }
        }
    }
    cancel_drop();return handled;
}

void files_event(Event e,Hit h){
    if(inspect_active()){inspect_event(e,h);return;}
    if(e.type==EV_PRESS){grab(e,h);return;}
    if(e.type==EV_MOVE&&drop.held){dragging(e);return;}
    if(e.type==EV_KEY&&drop.held){
        if(e.key==KEY_ESC){drop.cancelled=true;dirty=true;}
        return;
    }
    int cmd=0;
    if(e.type==EV_RELEASE&&e.button==4){
        if(h.action==TAB_OPEN)remove_page(h.index);
        else if((h.action==NAV||h.action==SELECT)&&reachable(h.index))add_page(h.index,false);
        return;
    }
    if(e.type==EV_SCROLL&&(h.action==TAB_OPEN||h.action==TAB_CLOSE)){
        switch_page(clamp(active_tab+e.scroll,0,num_tabs-1));return;
    }
    if(e.type==EV_SCROLL){page->scroll+=e.scroll>0?1:-1;dirty=true;return;}
    if(e.type==EV_RELEASE&&e.button==1)cmd=h.action;
    if(e.type==EV_RELEASE&&e.button==2&&(h.action==SELECT||inside(listing,e.x,e.y))){
        address=false;show_menu(h.action==SELECT?h.index:-1,e.x,e.y);return;
    }
    if(e.type==EV_KEY)cmd=keyboard(e);
    if(!cmd)return;
    dirty=true;
    if(cmd!=INFO)page->details=false;
    if(cmd!=ADDRESS&&cmd!=ADDRESS_GO)address=false;
    switch(cmd){
        case ADDRESS:
            if(!h.index)address_begin();
            else if(h.index==2)address=false;
            else {path_all=false;path_caret=strlen(location);}
            break;
        case ADDRESS_GO:address_go();break;
        case COPY_PATH:
            if(fs_path(node(page->selected)?page->selected:page->dir,clipboard,sizeof clipboard))
                {clipboard_record();toast(S_COPY,"Konum panoya kopyalandı.");}
            else toast(S_WARNING,"Konum panoya sığmıyor.");
            break;
        case OPEN_NEW:if(reachable(page->selected))add_page(page->selected,false);break;
        case TAB_OPEN:switch_page(h.index);break;
        case TAB_CLOSE:remove_page(h.index);break;
        case TAB_ADD:add_page(page->dir,false);break;
        case NAV:enter(h.index);break;
        case SELECT:
            if(page->selected==h.index&&page->clicked&&now-page->clicked<470&&!(e.mods&(MOD_CTRL|MOD_SHIFT))){show_item(page->selected);page->clicked=0;}
            else {pick(h.index,e.mods);page->clicked=e.mods?0:now;}
            break;
        case ACTION_BODY:select_one(-1);break;
        case BACK:navigate(-1);break;
        case FORWARD:navigate(1);break;
        case GO_UP:enter(node(page->dir)?node(page->dir)->parent:0);break;
        case VIEW_GRID:case VIEW_LIST:page->grid=cmd==VIEW_GRID;prefs.file_grid=page->grid;fs_change();page->scroll=0;break;
        case FIND:
            if(page->searching){reset_search();select_one(-1);}
            else{page->searching=true;page->all=false;select_one(-1);}
            break;
        case SORT:if(page->sort_order==h.index)page->reverse=!page->reverse;else{page->sort_order=h.index;page->reverse=page->sort_order!=SORT_NAME;}page->scroll=0;break;
        case FOLDER_ADD:if(page->dir!=FS_TRASH)new_folder(page->dir);break;
        case NOTE_ADD:if(page->dir!=FS_TRASH)new_note(page->dir);break;
        case WORD_ADD:case BOOK_ADD:
            if(page->dir!=FS_TRASH)office_create(page->dir,cmd==BOOK_ADD);
            break;
        case RENAME:if(page->dir!=FS_TRASH&&selection(NULL)==1)rename_file(page->selected);break;
        case DELETE:delete_item();break;
        case RESTORE:restore_item();break;
        case OPEN:show_item(page->selected);break;
        case INSPECT:if(selection(NULL)==1)inspect_open(page->selected);break;
        case PACK_FILES:{
            if(page->dir==FS_TRASH||!flush_editors())break;
            int chosen[FS_MAX],out=-1,total=selection(chosen);
            if(!total){toast(S_INFO,"Arşivlemek için dosya veya klasör seç.");break;}
            const char *error=archive_create(page->dir,chosen,total,&out);
            if(error){toast(S_WARNING,error);break;}
            reset_search();select_one(out);
            launch(APP_ARCHIVE,out);
            break;
        }
        case TRANSFER:launch(APP_TRANSFER,-1);break;
        case USE_DISK:settings_show(PREF_STORAGE);break;
        case MOVE:case COPY_FILE:queue(cmd==MOVE);break;
        case PASTE:paste();break;
        case INFO:if(selection(NULL)==1)page->details=!page->details;break;
        case EMPTY:confirm_action("Çöp Kutusu’nu boşalt","Kutudaki tüm öğeler kalıcı olarak silinecek.","Boşalt",1,purge);break;
        case SCROLL:page->scroll=(e.y-h.r.y-h.index/2)*((count+columns-1)/columns-visible)/max(1,h.r.h-h.index);break;
    }
}

