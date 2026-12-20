/* Opt-in session history. Only explicit copy operations call this module.
 * Never read input buffers, log text, or store history in a snapshot. File
 * groups retain versioned references only. Restoring one cannot move it. */
#include "apps.h"
enum { LIMIT=20 };
enum { ACTIVATE=1,DISABLE,DISMISS,USE,STAR,REMOVE,WIPE,ERASE };
typedef struct {
    void *data;
    int bytes,files,source,row,col;
    bool relative,star;
    Date at;
} Clip;
static Clip entries[LIMIT];
static bool enabled,stars_only;
static FileRef current_image;
static int origin_row,origin_col;
static bool origin_relative;
static void origin(int row,int col,bool relative){
    origin_row=row;origin_col=col;origin_relative=relative;
    sheet_clip_origin(row,col,relative);
}
static bool image(const FileRef *ref){
    return ref->id>=FS_FIRST&&ref->id<FS_MAX&&is_art(ref->id)&&
           node(ref->id)->type==NODE_PICTURE&&file_revision[ref->id]==ref->revision;
}
int clipboard_picture_id(void){return image(&current_image)?current_image.id:-1;}
static int total,focus,top,visible=5,filtered,indices[LIMIT];
static char query[72];
static int caret;
static bool all;
static bool usable(const Clip *c){
    const FileRef *r=c->data;
    for(int i=0;i<c->files;i++){
        int id=r[i].id;
        if(id<FS_FIRST||id>=FS_MAX||!node(id)||file_revision[id]!=r[i].revision||
           fs_child(FS_TRASH,id))return false;
    }
    return true;
}
static const char *label(const Clip *c){
    if(!c->files)return c->data;
    const FileRef *r=c->data;
    return usable(c)?node(r->id)->name:"Kaynak artık kullanılamıyor";
}
static void filter(void){
    filtered=0;
    for(int i=0;i<total;i++){
        Clip *c=entries+i;
        if(stars_only&&!c->star)continue;
        if(*query&&!search_match(label(c),query)&&
           !(c->source>=0&&c->source<APP_COUNT&&search_match(apps[c->source].name,query)))continue;
        indices[filtered++]=i;
    }
    focus=clamp(focus,0,max(0,filtered-1));
    top=clamp(top,max(0,focus-visible+1),min(focus,max(0,filtered-visible)));
    dirty=true;
}
static void erase(int i){
    if(i<0||i>=total)return;
    Clip *c=entries+i;
    page_release(c->data);
    --total;
    memmove(c,c+1,(total-i)*sizeof *c);
    entries[total]=(Clip){0};
}
static void clear(bool include_stars){
    for(int i=total-1;i>=0;i--)if(include_stars||!entries[i].star)erase(i);
    secure_erase(clipboard,sizeof clipboard);
    current_image=(FileRef){0};files_forget_copy();origin(0,0,false);
    focus=top=0;filter();
    logf_("Pano: cleared remaining=%d\n",total);
}
void clipboard_lock(void){
    clipboard_closed();
    clear(true);
}
static void promote(int at){
    Clip c=entries[at];
    if(at)memmove(entries+1,entries,at*sizeof(Clip));
    c.at=today;entries[0]=c;
}
static void remember(const void *data,int size,int n,int row,int col,bool relative){
    if(!enabled||size<1||size>(int)sizeof clipboard||popup==POP_CLIPBOARD)return;
    int id=foreground();
    for(int i=0;i<total;i++){
        Clip *c=entries+i;
        if(c->bytes==size&&c->files==n&&!memcmp(c->data,data,size)){
            c->row=row;c->col=col;c->relative=relative;c->source=id;
            promote(i);return;
        }
    }
    int last=total-1;
    if(total==LIMIT){
        while(last>=0&&entries[last].star)last--;
        if(last<0)return;
    }
    void *copy=page_acquire(size);if(!copy)return;
    memcpy(copy,data,size);
    if(total==LIMIT)erase(last);
    entries[total]=(Clip){.data=copy,.bytes=size,.files=n,.source=id,.row=row,.col=col,.relative=relative};
    total++;promote(total-1);
    logf_("Pano: recorded count=%d files=%d\n",total,n);
}
void clipboard_cells(int row,int col,bool relative){
    origin(row,col,relative);
    if(clipboard[0])remember(clipboard,strlen(clipboard)+1,0,row,col,relative);
}
void clipboard_record(void){clipboard_cells(0,0,false);}
void clipboard_picture(int id){
    if(id<FS_FIRST||!is_art(id)||node(id)->type!=NODE_PICTURE)return;
    current_image=(FileRef){id,file_revision[id]};
    remember(&current_image,sizeof current_image,1,0,0,false);
}
void clipboard_files(const int *ids,const u32 *versions,int count){
    if(count<1||count>FS_MAX)return;
    if(count==1){
        FileRef ref={ids[0],versions[0]};
        if(image(&ref))current_image=ref;
    }
    if(!enabled)return;
    FileRef refs[FS_MAX];
    for(int i=0;i<count;i++)refs[i]=(FileRef){ids[i],versions[i]};
    remember(refs,count*sizeof(FileRef),count,0,0,false);
}
static void toggle_history(void){
    if(enabled)clear(true);
    enabled=!enabled;
    clipboard_closed();
    if(enabled&&*clipboard){
        /* Only the current, ordinary clipboard is offered at activation. */
        int size=strlen(clipboard)+1;
        void *data=page_acquire(size);
        if(data){
            memcpy(data,clipboard,size);
            entries[0]=(Clip){.data=data,.bytes=size,.source=foreground(),.at=today,.row=origin_row,.col=origin_col,.relative=origin_relative};total=1;
        }
    }
    filter();
    logf_("Pano: active=%d count=%d\n",enabled,total);
}
void clipboard_closed(void){
    secure_erase(query,sizeof query);caret=top=focus=0;
    all=stars_only=false;
}
void clipboard_open(void){
    if(popup==POP_CLIPBOARD){set_popup(0);return;}
    clipboard_closed();
    for(int i=total-1;i>=0;i--)if(!usable(entries+i))erase(i);
    filter();set_popup(POP_CLIPBOARD);
    logf_("Pano: showing count=%d active=%d\n",total,enabled);
}
static void choose(int i){
    if(i<0||i>=total)return;
    if(!usable(entries+i)){
        erase(i);filter();toast(S_WARNING,"Kaynak değişti. Öğeleri yeniden kopyala.");return;
    }
    promote(i);
    const Clip *c=entries;
    int app=foreground();
    set_popup(0);
    logf_("Pano: restored files=%d target=%d\n",c->files,app);
    if(c->files){
        if(c->files==1&&image(c->data)){
            current_image=*(FileRef*)c->data;
            if(app==APP_PAINT){
                app_input(app,(Event){.type=EV_KEY,.key=KEY_V,.mods=MOD_CTRL},(Hit){.owner=app});
                return;
            }
        }
        files_history(c->data,c->files,app==APP_FILES);return;
    }
    secure_erase(clipboard,sizeof clipboard);
    memcpy(clipboard,c->data,c->bytes);
    origin(c->row,c->col,c->relative);
    if(app==APP_NOTES||app==APP_WRITER||app==APP_TERM||app==APP_WEB||app==APP_SHEET||(app==APP_FILES&&files_can_type())){
        Event paste={.type=EV_KEY,.key=KEY_V,.mods=MOD_CTRL};
        app_input(app,paste,(Hit){.owner=app});
    }else toast(S_COPY,"Metin panoya alındı. Ctrl + V ile yapıştırabilirsin.");
}
static void remove_one(int i){
    if(i<0||i>=total)return;
    const Clip *c=entries+i;
    if(!c->files&&!strcmp(clipboard,c->data)){
        secure_erase(clipboard,sizeof clipboard);
        origin(0,0,false);
    }else if(c->files){
        if(c->files==1&&!memcmp(&current_image,c->data,sizeof current_image))current_image=(FileRef){0};
        files_forget_copy();
    }
    erase(i);filter();
    logf_("Pano: removed remaining=%d\n",total);
}
static void star(int i){
    if(i<0||i>=total)return;
    int pinned=0;
    for(int j=0;j<total;j++)pinned+=entries[j].star;
    if(!entries[i].star&&pinned>=8){toast(S_INFO,"En çok sekiz öğe sabitlenebilir.");return;}
    entries[i].star=!entries[i].star;
    filter();
    logf_("Pano: starred=%d\n",entries[i].star);
}
static void snippet(char *s,int cap,const char *src){
    int n=0;
    bool gap=false;
    while(*src&&n<cap-6){
        u32 ch=utf8_next(&src);
        if(ch<=32||ch==127){gap=n>0;continue;}
        if(gap)s[n++]=' ';
        n+=utf8_write(s+n,ch);gap=false;
    }
    s[n]=0;
    if(!n)strcopy(s,"Boşluk",cap);
}
static void history_row(Rect r,int row){
    int i=indices[row];
    Clip *c=entries+i;
    bool selected=focus==row,hot=is_hot(USE,i);
    rounded(r,17,selected?th.selected:hot?th.hover:th.card,selected?245:188);
    if(selected)border(r,17,th.accent,150);
    hit(r,USE,i);
    int id=c->files==1&&image(c->data)?APP_PHOTOS:c->files?APP_FILES:c->source;
    app_icon(id>=0&&id<APP_COUNT?apps[id].icon:I_PRUVA,r.x+13,cy(r)-17,34);
    int x=r.x+58,limit=r.w-150;
    char sample[192],summary[112];
    snippet(sample,sizeof sample,label(c));
    trunc_text(x,cy(r)-11,limit,B14,th.ink,sample);
    const char *from=id>=0&&id<APP_COUNT?apps[id].name:"Pruva";
    if(c->files&&id!=APP_PHOTOS)FMT(summary,"%d öğe    ·    Dosyalar    ·    %02d:%02d",c->files,c->at.hour,c->at.minute);
    else FMT(summary,"%s    ·    %02d:%02d",from,c->at.hour,c->at.minute);
    trunc_text(x,cy(r)+11,limit,M12,th.subtle,summary);
    tool(box(right(r)-81,cy(r)-17,34,34),STAR,i,S_STAR,c->star?"Sabitlemeyi kaldır":"Sabitle",c->star);
    if(c->star){
        circle(right(r)-64,cy(r),16,th.accent,255);
        symbol(S_STAR,right(r)-74,cy(r)-10,20,WHITE);
    }
    tool(box(right(r)-43,cy(r)-17,34,34),REMOVE,i,S_CLOSE,"Geçmişten kaldır",false);
}
void clipboard_draw(void){
    owner=OWNER_POP;
    int height=enabled?min(594,sh-TOPBAR-32):342;
    Rect p=box(sw-477,TOPBAR+12,460,height);
    panel(p,30,true);hit(p,ACTION_BODY,0);
    int x=p.x+19,y=p.y+33,w=p.w-38;
    symbol(S_COPY,x+4,y-11,23,th.dark?th.ink:th.accent);
    text(x+38,y,B20,th.ink,"Pano");
    tool(box(right(p)-55,y-16,32,32),DISMISS,0,S_CLOSE,"Kapat",false);
    if(!enabled){
        Rect a=box(x,y+26,w,178);
        liquid_control(a,23,false);
        int mx=cx(a);
        app_icon(I_NOTES,mx-74,a.y+20,43);
        app_icon(I_FILES,mx+32,a.y+20,43);
        app_icon(I_TABLE,mx-26,a.y+16,52);
        center(mx,a.y+93,B18,th.ink,"Kopyaladıklarını yanında tut");
        center(mx,a.y+123,M14,th.subtle,"Son 20 metin, dosya veya görsel bellekte tutulur.");
        center(mx,a.y+146,M14,th.subtle,"Ekranı kilitlediğinde geçmişin temizlenir.");
        btn(box(x,bottom(p)-85,w,42),ACTIVATE,0,"Pano geçmişini aç",S_COPY,true,false);
        center(mx,bottom(p)-22,M12,th.subtle,"Enter ile aç   ·   Esc ile kapat");
        return;
    }
    char stats[28];FMT(stats,"%d / %d",total,LIMIT);
    text(x+106,y,M13,th.subtle,stats);
    toggle(box(right(p)-120,y-17,46,34),DISABLE,0,true);
    hit(box(right(p)-223,y-17,158,34),DISABLE,0);
    endtext(right(p)-133,y,M13,th.subtle,"Geçmiş");
    Rect search=box(x,y+29,w-53,41);
    liquid_control(search,20,false);
    symbol(S_SEARCH,x+13,cy(search)-9,18,th.subtle);
    int left=x+40;
    if(!query[0])text(left,cy(search),M14,th.faint,"Metin veya uygulama ara");
    else{
        Rect old=clip;
        clip=intersect(clip,box(left,search.y,search.w-79,search.h));
        int off=twn(M14,query,caret);
        int pos=left-max(0,off-search.w+86);
        if(all)rounded(box(pos,search.y+9,tw(M14,query),23),4,th.accent,68);
        text(pos,cy(search),M14,th.ink,query);
        fill(box(pos+off,search.y+11,1,19),th.accent,255);clip=old;
        tool(box(right(search)-35,search.y+4,31,32),ERASE,0,S_CLOSE,"Aramayı sil",false);
    }
    tool(box(right(p)-61,search.y,41,41),STAR,-1,S_STAR,"Sabitlenenleri göster · Tab",stars_only);
    y=bottom(search)+14;
    visible=max(1,(bottom(p)-y-69)/69);
    focus=clamp(focus,0,max(0,filtered-1));
    top=clamp(top,max(0,focus-visible+1),min(focus,max(0,filtered-visible)));
    if(!filtered){
        int mid=(y+bottom(p)-76)/2;
        symbol(stars_only?S_STAR:S_COPY,cx(p)-18,mid-56,36,th.faint);
        center(cx(p),mid+10,B16,th.ink,*query?"Eşleşen öğe yok":stars_only?"Sabitlenmiş öğe yok":"Panon boş");
        center(cx(p),mid+38,M13,th.subtle,*query?"Başka bir sözcük dene.":"Ctrl + C ile kopyala, Win + V ile buraya dön.");
    }
    for(int j=0;j<visible&&j+top<filtered;j++)
        history_row(box(x,y+j*69,w,62),top+j);
    if(filtered>visible){
        int h=visible*69-8,handle=h*visible/filtered;
        rounded(box(right(p)-11,y+(h-handle)*top/(filtered-visible),4,handle),2,th.faint,190);
    }
    y=bottom(p)-37;
    text(x+3,y,M12,th.subtle,"Enter   Yapıştır      Boşluk   Sabitle");
    btn(box(right(p)-147,y-17,128,35),WIPE,0,"Temizle",S_ERASER,false,!total);
}
void clipboard_input(Event e,Hit h){
    dirty=true;
    int action=0,index=filtered?indices[focus]:-1;
    if(e.type==EV_RELEASE&&e.button==1){action=h.action;index=h.index;}
    else if(e.type==EV_SCROLL){
        focus=clamp(focus+(e.scroll>0?2:-2),0,max(0,filtered-1));return;
    }else if(e.type==EV_KEY){
        int k=e.key;
        if(k==KEY_ESC)action=*query?ERASE:DISMISS;
        else if(k==KEY_F6)action=enabled?DISABLE:ACTIVATE;
        else if(!enabled){if(k==KEY_ENTER)action=ACTIVATE;}
        else if(k==KEY_TAB){action=STAR;index=-1;}
        else if(k==KEY_ENTER)action=USE;
        else if(k==KEY_UP||k==KEY_DOWN||k==KEY_PGUP||k==KEY_PGDN){
            int step=k==KEY_UP?-1:k==KEY_DOWN?1:k==KEY_PGUP?-visible:visible;
            focus=clamp(focus+step,0,max(0,filtered-1));
        }else if(k==KEY_DELETE&&(e.mods&MOD_CTRL)){clear(!!(e.mods&MOD_SHIFT));return;}
        else if(k==KEY_DELETE&&!*query)action=REMOVE;
        else if(k==KEY_SPACE&&!*query)action=STAR;
        else if((e.mods&MOD_CTRL)&&(k==KEY_C||k==KEY_X))return;
        else if(edit_line(e,query,sizeof query,&caret,&all)){focus=top=0;filter();}
    }
    if(action==DISMISS){set_popup(0);return;}
    if(action==ACTIVATE||action==DISABLE){toggle_history();return;}
    if(!enabled)return;
    switch(action){
        case WIPE:clear(false);break;
        case ERASE:secure_erase(query,sizeof query);caret=top=focus=0;all=false;filter();break;
        case STAR:
            if(index==-1){stars_only=!stars_only;focus=top=0;filter();}
            else star(index);
            break;
        case REMOVE:remove_one(index);break;
        case USE:choose(index);break;
    }
}
