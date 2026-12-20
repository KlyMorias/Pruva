/* The user's favourites and the list of running applications are distinct.
 * Moving an icon changes only the former. Closing or hiding a window never
 * changes the on-disk order. Codes here remain stable across AppIndex edits. */
#include "apps.h"
#include "dock.h"
static const int codes[APP_COUNT]={
    [APP_FILES]=1,[APP_WEB]=2,[APP_NOTES]=3,[APP_PHOTOS]=4,[APP_PAINT]=5,
    [APP_CALENDAR]=6,[APP_CALC]=7,[APP_MUSIC]=8,[APP_CLOCK]=9,[APP_TERM]=10,
    [APP_SHEET]=11,[APP_GAME]=12,[APP_ORBIT]=13,[APP_SAND]=14,[APP_TRANSFER]=15,
    [APP_MONITOR]=16,[APP_PLAYER]=17,[APP_STUDIO]=18,[APP_ARCHIVE]=19,
    [APP_SETTINGS]=20,[APP_GUIDE]=21,[APP_VIDEO]=22,[APP_PAPER]=23,[APP_WRITER]=24,[APP_RECORDER]=25
};
static const int defaults[]={APP_FILES,APP_WEB,APP_NOTES,APP_PHOTOS,APP_CALENDAR,
    APP_MUSIC,APP_CALC,APP_TERM,APP_SETTINGS};
static Rect slots[APP_COUNT];
static struct {
    int app,x,y,at;
    bool down,active,inside;
} drag;
static bool valid(int app){return app>=0&&app<APP_COUNT&&codes[app];}
static int find(const int *list,int count,int a){
    for(int i=0;i<count;i++)if(list[i]==a)return i;
    return -1;
}
static int load(int *items){
    if(prefs.pin_version!=1){
        memcpy(items,defaults,sizeof defaults);
        return COUNT(defaults);
    }
    int count=0;
    for(int j=0;j<COUNT(prefs.pinned)&&prefs.pinned[j];j++){
        for(int i=0;i<APP_COUNT;i++)
            if(codes[i]==prefs.pinned[j]&&find(items,count,i)<0)items[count++]=i;
    }
    return count;
}
static void persist(const int *items,int n){
    if(n<0||n>COUNT(prefs.pinned))return;
    memset(prefs.pinned,0,sizeof prefs.pinned);prefs.pin_version=1;
    for(int i=0;i<n;i++)prefs.pinned[i]=codes[items[i]];
    fs_change();dirty=true;
    logf_("Dock: pinned=%d first=%d\n",n,n?items[0]:-1);
}
static int arrange(int *pins,int n,int app,int at){
    int old=find(pins,n,app);
    if(old>=0){
        for(int i=old;i<n-1;i++)pins[i]=pins[i+1];
        n--;
    }
    if(at>=0&&n<COUNT(prefs.pinned)&&valid(app)){
        at=min(at,n);
        for(int i=n;i>at;i--)pins[i]=pins[i-1];
        pins[at]=app;n++;
    }
    return n;
}
static void place(int app,int at){
    int list[APP_COUNT],n=load(list);
    n=arrange(list,n,app,at);
    persist(list,n);
    logf_("Dock: app=%d index=%d\n",app,find(list,n,app));
}
int dock_items(int *entries){
    int n=load(entries);
    if(drag.active&&drag.inside)n=arrange(entries,n,drag.app,drag.at);
    for(int i=0;i<APP_COUNT;i++)
        if(windows[i].open&&find(entries,n,i)<0)entries[n++]=i;
    return n;
}
void dock_slot(int a,Rect area){if(valid(a))slots[a]=area;}
void dock_shortcut(int pos){
    int list[APP_COUNT],n=dock_items(list);
    if(pos>=0&&pos<n)launch(list[pos],-1);
}
void dock_cancel(void){
    if(drag.down)dirty=true;
    drag.down=drag.active=false;
}
void dock_grab(int app,Event e){
    dock_cancel();
    if(!valid(app)||e.button!=1)return;
    drag.down=true;drag.app=app;drag.x=e.x;drag.y=e.y;
}
bool dock_move(Event e){
    if(!drag.down)return false;
    if(!drag.active&&abs_i(e.x-drag.x)<6&&abs_i(e.y-drag.y)<6)return true;
    int list[APP_COUNT],n=load(list);
    Rect r=slots[drag.app];
    drag.active=true;
    drag.inside=e.y>=r.y-26&&e.y<bottom(r)+16;
    /* The entire row uses fixed hit slots. Insertion is computed from
     * the first pinned slot and its pitch, independent of icon zoom. */
    int left=r.x,lowest=r.x;
    for(int i=0;i<n;i++)if(slots[list[i]].w)lowest=min(lowest,slots[list[i]].x);
    left=lowest;
    int last=n-(find(list,n,drag.app)>=0);
    drag.at=clamp((e.x-left)/max(1,r.w),0,last);
    dirty=true;
    return true;
}
bool dock_dragging(int a){return drag.active&&drag.inside&&drag.app==a;}
void dock_drag_draw(Rect area){
    if(!drag.active)return;
    int size=clamp(slots[drag.app].w,34,61);
    Rect b=box(pointer_x-size/2,pointer_y-size/2,size,size);
    if(!drag.inside){
        Rect hint=box(clamp(pointer_x-93,12,sw-198),min(area.y-60,max(TOPBAR+4,b.y-53)),186,37);
        shadow(hint,18,8,62);frosted(hint,18,0x0b1522,180);
        center(cx(hint),cy(hint),B13,WHITE,"Sıralamayı iptal et");
    }
    shadow(b,size/4,15,111);
    app_icon(apps[drag.app].icon,b.x,b.y,size);
}
bool dock_release(Event e){
    if(!drag.down||e.button!=1)return false;
    bool done=drag.active;
    if(done&&drag.inside)place(drag.app,drag.at);
    dock_cancel();return done;
}

enum { SHOW=1,PIN,PREV,NEXT,QUIT,STYLE,RESET };
typedef struct {int action,icon;const char *text;} Entry;
static int choice,selected,rows;
static Entry menu[8];
static Rect frame;
static void add(int a,int icon,const char *text){
    if(rows<COUNT(menu))menu[rows++]=(Entry){a,icon,text};
}
void dock_context(int app,int x,int y){
    if(app!=-1&&!valid(app))return;
    int list[APP_COUNT],n=load(list),at=find(list,n,app);
    choice=app;selected=0;rows=0;
    if(valid(app)){
        add(SHOW,windows[app].open?S_PANELS:S_ARROW,windows[app].open?"Öne getir":"Aç");
        add(PIN,S_STAR,at<0?"Çubuğa sabitle":"Çubuktan kaldır");
        if(at>0)add(PREV,S_LEFT,"Sola taşı");
        if(at>=0&&at<n-1)add(NEXT,S_RIGHT,"Sağa taşı");
        if(windows[app].open)add(QUIT,S_CLOSE,"Pencereyi kapat");
    }
    add(STYLE,S_GRID,"Simgeler ve cam");
    if(app<0)add(RESET,S_UNDO,"İlk sıraya döndür");
    int h=rows*39+77;
    frame=box(clamp(x-125,10,sw-260),clamp(y-h-12,TOPBAR+8,sh-h-12),250,h);
    set_popup(POP_DOCK);
    logf_("Dock menu: app=%d pinned=%d\n",app,at);
}
void dock_menu(void){
    owner=OWNER_POP;
    panel(frame,23,true);hit(frame,ACTION_BODY,0);
    app_icon(choice<0?I_LAUNCH:apps[choice].icon,frame.x+17,frame.y+14,32);
    trunc_text(frame.x+60,frame.y+30,frame.w-77,B15,th.ink,choice<0?"Simge çubuğu":apps[choice].name);
    fill(box(frame.x+19,frame.y+57,frame.w-38,1),th.faint,66);
    for(int i=0;i<rows;i++){
        Entry e=menu[i];
        Rect r=box(frame.x+10,frame.y+65+i*39,frame.w-20,37);
        sidebar_row(r,e.action,i,e.icon,e.text,selected==i);
    }
}
static void perform(int i){
    if(i<0||i>=rows)return;
    int app=choice,list[APP_COUNT],n=load(list),at=find(list,n,app);
    set_popup(0);
    switch(menu[i].action){
        case SHOW:launch(app,-1);break;
        case PIN:place(app,at<0?n:-1);break;
        case PREV:if(at>0)place(app,at-1);break;
        case NEXT:if(at>=0&&at<n-1)place(app,at+1);break;
        case QUIT:close_app(app);break;
        case STYLE:settings_show(PREF_GLASS);break;
        case RESET:prefs.pin_version=0;memset(prefs.pinned,0,sizeof prefs.pinned);
            dirty=true;fs_change();logf_("Dock: restored defaults\n");break;
    }
}
void dock_input(Event e,Hit h){
    if(e.type==EV_KEY){
        if(e.key==KEY_UP||e.key==KEY_DOWN||e.key==KEY_TAB){
            int dir=(e.key==KEY_UP||(e.key==KEY_TAB&&(e.mods&MOD_SHIFT)))?-1:1;
            selected=(selected+dir+rows)%max(1,rows);dirty=true;
        }else if(e.key==KEY_ENTER||e.key==KEY_SPACE)perform(selected);
        else if(e.key==KEY_ESC)set_popup(0);
        return;
    }
    if(h.owner!=OWNER_POP||h.action<=0)return;
    if(e.type==EV_MOVE&&selected!=h.index){selected=h.index;dirty=true;}
    if(e.type==EV_RELEASE&&e.button==1)perform(h.index);
}
