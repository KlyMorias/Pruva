#include "apps.h"
#include "dock.h"
#include "alerts.h"
#include "lock.h"
#include "network.h"

enum { HOME=1, QUICK, DATE_MENU, OPEN, DOCK_APP, SETUP_NOW, TRASH, OPEN_NODE, SWITCH_THEME,
       SWITCH_KBD, SWITCH_SOUND, BRIGHT, VOLUME, PREFERENCES, SHOW_DESK, POWER, OPEN_DAY, POP_BODY,
       SEARCH_ITEM, CREATE_FOLDER, CREATE_NOTE, CREATE_DOC, CREATE_BOOK, HIDE_ICONS, CONTEXT_BASE, APP_MENU, END_MENU, SWITCH_CHOOSE, SEARCH_PAGE, CAPTURE, LOCK_SESSION, SPACES, MEDIA_KEY, MEDIA_SEEK, ALERTS };
int popup;
static int menu_x,menu_y;
static int toast_icon;
static u64 toast_until;
static char toast_line[176];
static char query[65];
static int sel,caret,match_count,results[FS_MAX+APP_COUNT];
static bool mark_all,meta_pressed,was_failed;
static u64 hover_since;
static int tooltip_id,tooltip_owner,tooltip_index;
static bool tip_seen;
static int selected_node;
static u64 node_click;
static int selected_day;
static int date_w;
static int apps_top;
enum { LAUNCH_COLS=6,LAUNCH_ROWS=4,PAGE_SIZE=LAUNCH_COLS*LAUNCH_ROWS };
static Rect dock_box;

void toast(int sym,const char *s){
    if(!alerts_post(sym,s))return;
    toast_icon=sym;COPY(toast_line,s);toast_until=now+2950;dirty=true;
}
bool save_changes(void){
    bool ok=recorder_finish();
    ok=flush_editors()&&ok;
    return fs_save()&&ok;
}
void switch_look(void){
    prefs.dark=!prefs.dark;
    apply_preferences();fs_change();
}
void switch_layout(void){
    prefs.us=!prefs.us;layout_us=prefs.us;fs_change();dirty=true;
    toast(S_KEYBOARD,prefs.us?"İngilizce ABD klavye":"Türkçe Q klavye");
}
void set_light(int n){screen_light=prefs.light=clamp(n,20,100);fs_change();dirty=true;}
void draw_slider(Rect r,int value,int action){
    int x=r.x+7,range=r.w-14,v=range*clamp(value,0,100)/100;
    rounded(box(x,cy(r)-3,range,6),3,th.line,255);rounded(box(x,cy(r)-3,v,6),3,th.accent,255);
    circle(x+v,cy(r),9,th.accent,255);circle(x+v,cy(r),5,WHITE,245);
    hit(r,action,0);
}
void sidebar_row(Rect r,int a,int index,int sym,const char *label,bool active){
    bool hot=is_hot(a,index);
    if(active||hot)rounded(r,min(15,r.h/2),active?th.selected:th.hover,active?203:134);
    Color col=active&&!th.dark?th.accent:active?th.ink:th.subtle;
    symbol(sym,r.x+11,cy(r)-10,20,col);
    trunc_text(r.x+41,cy(r),r.w-46,active?B14:M14,col,label);
    hit(r,a,index);
}
void day_text(char *s,int capacity,Date d,bool year){
    if(year)fmt(s,capacity,"%d %s %d",d.day,months[d.month-1],d.year);
    else fmt(s,capacity,"%d %s",d.day,months[d.month-1]);
}
void clock_text(char *s,int capacity,Date d,bool sec){
    if(sec)fmt(s,capacity,"%02d:%02d:%02d",d.hour,d.minute,d.second);
    else fmt(s,capacity,"%02d:%02d",d.hour,d.minute);
}
static void results_build(void){
    match_count=0;
    /* An app's own name takes precedence over generic terms in another
     * app's keywords. Keep the launcher order stable within each group. */
    for(int group=0;group<(*query?3:1);group++)for(int i=0;i<APP_COUNT;i++){
        if(i==APP_SETUP&&(payload->installed||job.phase==INST_DONE))continue;
        bool name=*query&&search_match(apps[i].name,query);
        int rank=!*query?0:name?(search_match(query,apps[i].name)?0:1):
            search_match(apps[i].keywords,query)?2:-1;
        if(rank==group)results[match_count++]=i;
    }
    if(*query)for(int i=1;i<FS_MAX;i++)if(node(i)&&!fs_child(FS_TRASH,i)&&search_match(node(i)->name,query))results[match_count++]=APP_COUNT+i;
    sel=clamp(sel,0,max(0,match_count-1));
}
void set_popup(int p){
    if(popup==POP_CLIPBOARD&&p!=POP_CLIPBOARD)clipboard_closed();
    dock_cancel();popup=p;dirty=true;
    if(p==POP_LAUNCH){sel=caret=0;query[0]=0;mark_all=false;results_build();}
    if(p==POP_DATE)selected_day=today.day;
}
void desktop_begin(void){
    set_popup(POP_CLOSED);
    was_failed=fs_failed;
    if(fs_failed)toast(S_WARNING,"Kayıt alanı açılamadı. Bu oturum geçici.");
    else if(boot->recovery)toast(S_WARNING,"Yedek sistem açıldı. Ayarlar’dan ana kopyayı denetle.");
    else if(fs_recovered)toast(S_INFO,"Son sağlam kayıttan açıldı.");
}
static void shortcuts(void){
    owner=OWNER_DESKTOP;hit(SCREEN,ACTION_BODY,0);
    if(!prefs.show_desktop)return;
    int ids[FS_MAX+3],n=0;
    if(!payload->installed&&job.phase!=INST_DONE)ids[n++]=-APP_SETUP-1;
    ids[n++]=-APP_GUIDE-1;
    for(int i=FS_FIRST;i<FS_MAX;i++)if(node(i)&&node(i)->parent==FS_DESK)ids[n++]=i;
    int percol=max(1,(desk_bottom()-TOPBAR-18)/103);
    n=min(n,percol*max(1,(sw-16)/112));
    for(int j=0;j<n;j++){
        int id=ids[j],a=-id-1;
        Rect r=box(17+(j/percol)*112,TOPBAR+19+(j%percol)*103,106,90);
        bool hot=is_hot(OPEN_NODE,id);
        if(hot||selected_node==id){rounded(r,14,WHITE,hot?45:28);border(r,14,WHITE,65);}
        int image=id>0?file_icon(id):apps[a].icon;
        int size=50;shadow(box(cx(r)-25,r.y+8,50,50),14,11,72);
        app_icon(image,cx(r)-size/2,r.y+8,size);
        char name[FS_NAME+4];COPY(name,id>0?node(id)->name:apps[a].name);
        if(tw(B13,name)>98){
            int len=strlen(name);
            while(len&&tw(B13,name)>82){len=prev_char(name,len);name[len]=0;}
            CAT(name,"…");
        }
        center(cx(r)+1,r.y+70,B13,0x04111c,name);
        center(cx(r),r.y+69,B13,WHITE,name);
        hit(r,OPEN_NODE,id);
    }
}
static void mark_top(Rect r,int a,int p,bool active){
    if(is_hot(a,p)||active)rounded(inset(r,3),15,WHITE,active?54:36);
    hit(r,a,p);
}
static void bar(void){
    owner=OWNER_BAR;
    Rect row=box(0,0,sw,TOPBAR);
    frosted(row,0,0x0b1923,th.dark?151:117);
    hit(row,ACTION_BODY,0);
    mark_top(box(7,1,110,36),HOME,0,popup==POP_LAUNCH);
    symbol(I_PRUVA,17,6,26,WHITE);text(51,19,B16,WHITE,"Pruva");
    symbol(S_DOWN,97,13,12,WHITE);
    fill(box(127,11,1,16),WHITE,75);
    int front=foreground();const char *app=front<0?"Masaüstü":apps[front].name;
    Rect tab=box(135,1,tw(M14,app)+24,36);
    mark_top(tab,SHOW_DESK,0,false);text(tab.x+12,19,M14,WHITE,app);
    char t[24],date[80];clock_text(t,sizeof t,today,prefs.seconds);
    static const char *m[]={"Oca","Şub","Mar","Nis","May","Haz","Tem","Ağu","Eyl","Eki","Kas","Ara"};
    static const char *d[]={"Pzt","Sal","Çar","Per","Cum","Cmt","Paz"};
    FMT(date,"%d %s %s",today.day,m[today.month-1],d[day_of_week(today.year,today.month,today.day)]);
    date_w=tw(M14,date)+tw(B14,t)+42;
    int x=sw-6-date_w;
    mark_top(box(x,1,date_w,36),DATE_MENU,0,popup==POP_DATE);
    text(x+12,19,M14,WHITE,date);endtext(sw-20,19,B14,WHITE,t);
    x-=111;
    mark_top(box(x,1,109,36),QUICK,0,popup==POP_QUICK);
    symbol(web_connected()?S_NET:S_OFFLINE,x+11,10,18,WHITE);
    symbol(prefs.muted?S_MUTE:S_SOUND,x+44,9,20,WHITE);
    symbol(S_SLIDERS,x+80,9,20,WHITE);
    x-=40;mark_top(box(x,1,40,36),SWITCH_KBD,0,false);center(x+20,19,B13,WHITE,prefs.us?"US":"TR");
    x-=41;mark_top(box(x,1,40,36),HOME,1,false);symbol(S_SEARCH,x+10,9,20,WHITE);
    x-=40;
    Rect bell=box(x,1,40,36);
    mark_top(bell,ALERTS,0,popup==POP_ALERTS);
    symbol(prefs.quiet?S_SLEEP:S_BELL,x+10,9,20,WHITE);
    if(alerts_new()){
        circle(x+29,10,5,0x162034,202);
        circle(x+29,10,4,0x82ecff,255);
    }
    tip(bell,ALERTS,0,"Bildirimler · Win + B");
    if(recorder_active()){
        x-=94;
        recorder_badge(x,7);
        tip(box(x,1,91,36),OPEN,APP_RECORDER,"Kayıt sürüyor · Ses Kaydı’nı aç");
    }
    int middle=sw/2;
    Rect desks=box(middle-45,1,90,36);
    if(desks.x>right(tab)+8&&right(desks)+8<x){
        mark_top(desks,SPACES,0,popup==POP_SPACES);
        symbol(S_PANELS,desks.x+10,10,18,WHITE);
        for(int i=0;i<DESKTOPS;i++){
            int span=i==active_space?12:5;
            rounded(box(desks.x+42+16*i-span/2,17,span,5),3,WHITE,i==active_space?250:127);
        }
        tip(desks,SPACES,0,"Masaüstleri · Win + Tab");
    }
    if(!volume&&x>right(desks)+144){
        int a=payload->installed?PREFERENCES:SETUP_NOW;
        Rect tag=box(x-133,7,123,24);
        rounded(tag,12,WHITE,is_hot(a,PREF_STORAGE)?63:34);
        circle(tag.x+13,cy(tag),3,fs_failed?0xff9488:0x87ffe1,255);
        text(tag.x+24,cy(tag),B12,WHITE,fs_failed?"Geçici oturum":"Deneme modu");
        tip(tag,a,PREF_STORAGE,fs_failed?"Disk durumu":"Pruva’yı kur");
    }
}
/* Stationary hit targets with a small, time-based lift for the icon
 * under the pointer and its neighbours. Window focus stays visible
 * even when pointer animation is disabled. */
static int lifts[APP_COUNT+2];
static u64 dock_time;
static bool dock_moving;
static void dock(void){
    owner=OWNER_DOCK;
    int entries[APP_COUNT+2]={-1};
    int n=1+dock_items(entries+1);
    entries[n++]=-2;
    bool compact=dock_height()<=66;
    int step=min(compact?49:60,(sw-52)/n);
    int size=min(step-10,compact?36:48);
    int h=min(size+28,compact?57:76);
    int w=n*step+34,x=(sw-w)/2,y=sh-h-(sh<700?9:compact?14:15);
    Rect frame=box(x,y,w,h);dock_box=frame;
    int round=h*41/100;
    shadow(frame,round,21,90);
    frosted(frame,round,th.dark?0x10141c:0x344756,th.dark?112:68);
    if(glass_finish!=GLASS_SOLID)border(inset(frame,1),round-1,WHITE,27);
    hit(frame,ACTION_BODY,0);
    int left=x+11;
    int hot_index=-10;
    if(!popup&&!modal_open&&hover.owner==OWNER_DOCK)
        for(int j=0;j<n;j++)if(entries[j]==hover.index&&hover.action==(entries[j]==-1?HOME:entries[j]==-2?TRASH:DOCK_APP))hot_index=j;
    int dt=now>dock_time?(int)min(46,(int)(now-dock_time)):1;
    dock_moving=false;
    for(int j=0;j<n;j++){
        int a=entries[j];
        if(j==1||j==n-1){
            fill(box(left+3,y+14,1,h-28),WHITE,73);left+=7;
        }
        Rect r=box(left,y,step,h);
        int act=a==-1?HOME:a==-2?TRASH:DOCK_APP;
        int im=a==-1?I_LAUNCH:a==-2?I_TRASH:apps[a].icon;
        bool hot=hot_index==j,on=a>=0&&windows[a].open;
        dock_slot(a,r);
        if(dock_dragging(a)){
            rounded(box(cx(r)-size/2,cy(r)-size/2,size,size),size/4,WHITE,57);
            tip(r,act,a,apps[a].name);left+=step;
            continue;
        }
        int *rise=&lifts[a+2];
        int wish=prefs.reduce_motion?0:hot?256:abs_i(j-hot_index)==1?60:0;
        if(prefs.reduce_motion)*rise=0;
        if(wish!=*rise){
            *rise+=clamp(wish-*rise,-3*dt,3*dt);
            if(wish!=*rise)dock_moving=true;
        }
        int z=size+*rise*min(9,step-size-2)/256;
        if(is_down(act,a)&&hot&&!prefs.reduce_motion)z-=3;
        int iy=cy(r)-1-z/2-(*rise*10+127)/256;
        bool active=a>=0&&foreground()==a;
        Rect b=box(cx(r)-z/2,iy,z,z);
        if(prefs.reduce_motion&&hot)rounded(inset(b,-4),z/3,WHITE,65);
        shadow(b,z*27/100,hot?11:6,hot?112:79);
        app_icon(im,b.x,b.y,z);
        if(on){
            int len=windows[a].hidden?4:active?13:6;
            if(windows[a].space!=active_space)len=4;
            Rect mark=box(cx(r)-len/2,bottom(frame)-8,len,3);
            rounded(inset(mark,-1),2,0x04101a,74);
            rounded(mark,2,active?0xcdffff:WHITE,active?255:207);
        }
        const char *label=a==-1?"Uygulamalar":a==-2?"Çöp Kutusu":apps[a].name;
        tip(r,act,a,label);left+=step;
    }
    dock_drag_draw(frame);
    dock_time=now;
}
static void flyout(Rect r,int rad){
    owner=OWNER_POP;
    rad=min(32,rad);
    shadow(r,rad,32,77);
    frosted(r,rad,th.dark?0x101722:0xf6f9ff,th.dark?156:176);
    hit(r,POP_BODY,0);
}
static void launcher(void){
    int w=min(sw-48,784),h=min(dock_box.y-TOPBAR-30,594);
    int x=(sw-w)/2,y=dock_box.y-14-h;
    int gutter=27,ih=h<470?38:56;
    Rect p=box(x,y,w,h);flyout(p,32);
    Rect search=box(x+gutter,y+22,w-2*gutter,46);
    liquid_control(search,23,false);
    symbol(S_SEARCH,search.x+15,cy(search)-10,20,th.faint);
    if(!*query)text(search.x+49,cy(search),R15,th.faint,"Uygulama veya dosya ara");
    else{
        clip=inset(search,8);int off=twn(M15,query,caret);
        int sx=search.x+48-max(0,off-search.w+96);
        if(mark_all)rounded(box(sx,search.y+10,tw(M15,query),26),4,th.accent,55);
        text(sx,cy(search),M15,th.ink,query);fill(box(sx+off+1,search.y+13,2,21),th.accent,255);
        clip=SCREEN;
    }
    tool(box(right(search)-38,search.y+7,31,31),END_MENU,0,S_CLOSE,"Kapat",false);
    text(x+gutter+4,y+95,B16,th.ink,*query?"Arama sonuçları":"Uygulamalar");
    int rows=LAUNCH_ROWS,cols=LAUNCH_COLS,cellw=(w-2*gutter)/cols,cellh=(h-190)/rows;
    apps_top=sel/PAGE_SIZE*PAGE_SIZE;
    for(int i=0;i<PAGE_SIZE&&apps_top+i<match_count;i++){
        int index=apps_top+i,id=results[index];
        Rect r=box(x+gutter+(i%cols)*cellw,y+113+(i/cols)*cellh,cellw-3,cellh-3);
        bool hot=is_hot(SEARCH_ITEM,index);
        if(hot||(sel==index&&(*query||sel>0)))rounded(r,20,th.card,hot?160:146);
        int im=id<APP_COUNT?apps[id].icon:file_icon(id-APP_COUNT);
        const char *s=id<APP_COUNT?apps[id].name:node(id-APP_COUNT)->name;
        int sz=min(ih,cellh-30);
        Rect tile=box(cx(r)-sz/2,cy(r)-sz/2-10,sz,sz);
        shadow(tile,sz*27/100,6,51);
        app_icon(im,tile.x,tile.y,sz);
        int len=min(r.w-10,tw(M13,s));
        trunc_text(cx(r)-len/2,cy(r)+sz/2+8,r.w-6,M13,th.ink,s);
        hit(r,SEARCH_ITEM,index);
    }
    if(match_count==0)center(cx(p),cy(p),M16,th.subtle,"Sonuç bulunamadı.");
    if(match_count>PAGE_SIZE){
        char buf[48];FMT(buf,"%d / %d",sel/PAGE_SIZE+1,(match_count+PAGE_SIZE-1)/PAGE_SIZE);
        endtext(right(search)-85,y+95,M13,th.subtle,buf);
        if(sel>=PAGE_SIZE)tool(box(right(search)-75,y+79,32,31),SEARCH_PAGE,-1,S_LEFT,"Önceki sayfa",false);
        if(apps_top+PAGE_SIZE<match_count)tool(box(right(search)-37,y+79,32,31),SEARCH_PAGE,1,S_RIGHT,"Sonraki sayfa",false);
    }
    int fy=bottom(p)-35;
    fill(box(x+gutter,fy-33,w-2*gutter,1),th.faint,53);
    avatar(x+gutter+21,fy,17,prefs.name);
    trunc_text(x+gutter+51,fy,240,B14,th.ink,prefs.name);
    tool(box(right(p)-148,fy-18,36,36),LOCK_SESSION,0,S_LOCK,"Kilitle · Win + L",false);
    tool(box(right(p)-105,fy-18,36,36),PREFERENCES,PREF_LOOK,S_SETTINGS,"Ayarlar",false);
    tool(box(right(p)-62,fy-18,36,36),POWER,0,S_POWER,"Güç",false);
}
static void quick_music(Rect r){
    MediaInfo status=player_info();
    liquid_control(r,21,false);
    tip(r,OPEN,APP_PLAYER,"Dalga’yı aç");
    int x=r.x+12,y=r.y+11;
    picture(box(x,y,44,44),12,status.title&&status.title[0]&&strcmp(status.title,"Kıyıda")?W_GECE:W_EGE);
    trunc_text(x+54,y+11,119,B14,th.ink,status.title);
    char t[52];
    if(status.loading)FMT(t,"Hazırlanıyor   %%%d",status.fraction/10);
    else FMT(t,"%s   %u:%02u / %u:%02u",status.codec,status.elapsed/60,
             status.elapsed%60,status.duration/60,status.duration%60);
    trunc_text(x+54,y+33,119,M12,th.subtle,t);
    int mx=right(r)-67;
    tool(box(mx-53,y+5,33,34),MEDIA_KEY,-1,S_PREV,"Önceki parça",false);
    tool(box(mx+20,y+5,33,34),MEDIA_KEY,1,S_NEXT,"Sonraki parça",false);
    circle(mx,y+22,is_hot(MEDIA_KEY,0)?19:17,th.accent,255);
    symbol(status.playing?S_PAUSE:S_PLAY,mx-10,y+12,20,WHITE);
    tip(box(mx-19,y+3,38,38),MEDIA_KEY,0,status.playing?"Duraklat":"Çal");
    Rect line=box(r.x+17,bottom(r)-19,r.w-34,5);
    rounded(line,3,th.faint,72);
    int elapsed=clamp(status.fraction*line.w/1000,0,line.w);
    rounded(box(line.x,line.y,elapsed,line.h),3,th.accent,255);
    if(!status.loading){
        if(is_hot(MEDIA_SEEK,0))circle(line.x+elapsed,cy(line),6,th.accent,255);
        tip(box(line.x,line.y-7,line.w,19),MEDIA_SEEK,0,"Konuma git");
    }
}
static void quick(void){
    bool player=windows[APP_PLAYER].open;
    Rect p=box(sw-374,TOPBAR+10,360,427+(player?94:0));
    flyout(p,23);int x=p.x+22,y=p.y+33;
    text(x,y,B18,th.ink,"Hızlı ayarlar");
    tool(box(right(p)-98,y-18,36,36),CAPTURE,0,S_CAPTURE,"Alanı yakala · Win + Shift + S",false);
    tool(box(right(p)-56,y-18,36,36),PREFERENCES,PREF_LOOK,S_SETTINGS,"Ayarlar",false);
    const int actions[]={SWITCH_THEME,SWITCH_KBD,SWITCH_SOUND,PREFERENCES};
    int symbols[]={th.dark?S_SLEEP:S_SUN,S_KEYBOARD,prefs.muted?S_MUTE:S_SOUND,web_connected()?S_NET:S_OFFLINE};
    const char *names[]={"Görünüm","Klavye","Ses","Ağ"};
    const char *labels[]={th.dark?"Koyu":"Açık",prefs.us?"İngilizce":"Türkçe Q",prefs.muted?"Sessiz":"Açık",web_connected()?"Bağlı":"Çevrimdışı"};
    for(int i=0;i<4;i++){
        Rect r=box(x+i%2*163,y+33+i/2*80,153,70);
        int a=actions[i],v=i==3?PREF_NETWORK:0;
        liquid_control(r,21,is_hot(a,v));
        bool on=i==0?th.dark:i==1?prefs.us:i==2?!prefs.muted&&master_level():web_connected();
        circle(r.x+26,cy(r),17,on?th.accent:th.faint,on?255:29);
        symbol(symbols[i],r.x+16,cy(r)-10,20,on?WHITE:th.ink);
        text(r.x+50,cy(r)-11,B14,th.ink,names[i]);
        text(r.x+50,cy(r)+10,M12,th.subtle,labels[i]);hit(r,a,v);
    }
    int py=y+215;
    symbol(S_SUN,x,py-11,22,th.ink);
    draw_slider(box(x+31,py-15,237,30),(prefs.light-20)*100/80,BRIGHT);
    char light[16];FMT(light,"%%%d",prefs.light);endtext(x+316,py,M14,th.ink,light);
    py+=42;
    symbol(prefs.muted||!master_level()?S_MUTE:S_SOUND,x,py-11,22,th.ink);
    int level=prefs.muted?0:master_level();
    draw_slider(box(x+31,py-15,237,30),level,VOLUME);
    FMT(light,"%%%d",level);endtext(x+316,py,M14,th.ink,light);
    btn(box(x,y+292,316,38),PREFERENCES,PREF_STORAGE,volume?"Disk ve depolama":"Oturum ve depolama",S_DISK,false,false);
    if(player)quick_music(box(x,y+341,316,84));
    int fy=bottom(p)-32;
    avatar(x+17,fy,16,prefs.name);
    trunc_text(x+43,fy,200,B14,th.ink,prefs.name);
    tool(box(right(p)-102,fy-17,34,34),LOCK_SESSION,0,S_LOCK,"Kilitle · Win + L",false);
    tool(box(right(p)-56,fy-17,34,34),POWER,0,S_POWER,"Güç",false);
}
static void date_menu(void){
    Rect r=box(sw-368,TOPBAR+10,354,386);flyout(r,23);
    int x=r.x+22,y=r.y+34;
    char title[80];FMT(title,"%s %d",months[today.month-1],today.year);
    text(x,y,B20,th.ink,title);
    symbol(S_CALENDAR,right(r)-47,y-11,22,th.ink);
    draw_month(box(x-2,y+34,r.w-40,234),today.year,today.month,selected_day,OPEN_DAY);
    btn(box(x,bottom(r)-61,r.w-44,39),OPEN,APP_CALENDAR,"Takvimi aç",0,false,false);
}
enum {CONTEXT_H=22+7*42};
static void context(void){
    Rect r=box(menu_x,menu_y,245,CONTEXT_H);
    flyout(r,18);
    const int act[]={CREATE_FOLDER,CREATE_NOTE,CREATE_DOC,CREATE_BOOK,PREFERENCES,HIDE_ICONS,PREFERENCES};
    const int val[]={0,0,0,0,PREF_LOOK,0,PREF_ABOUT};
    const int sym[]={S_NEWFOLDER,S_NOTE,S_PEN,S_TABLE,S_PALETTE,S_GRID,S_INFO};
    const char *title[]={"Yeni klasör","Yeni not","Yeni belge","Yeni tablo","Kişiselleştir",prefs.show_desktop?"Simgeleri gizle":"Simgeleri göster","Pruva hakkında"};
    for(int i=0;i<COUNT(title);i++)sidebar_row(box(r.x+10,r.y+11+i*42,r.w-20,40),act[i],val[i],sym[i],title[i],false);
}
static void show_hint(void){
    if(!hover.hint||modal_open||popup!=POP_CLOSED||pointer_buttons)return;
    bool docked=hover.owner==OWNER_DOCK;
    if(!docked&&now-hover_since<570)return;
    tip_seen=true;
    int w=tw(B13,hover.hint)+26;
    int x=clamp(cx(hover.r)-w/2,6,sw-w-6);
    int y=docked?dock_box.y-54:hover.r.y-41;
    if(y<TOPBAR)y=bottom(hover.r)+7;
    Rect r=box(x,y,w,31);
    shadow(r,16,9,63);frosted(r,16,0x101a29,177);center(cx(r),cy(r),B13,WHITE,hover.hint);
}
static void notify_view(void){
    if(!toast_until||modal_open||popup)return;
    int w=clamp(tw(M14,toast_line)+76,190,sw-54);
    Rect r=box((sw-w)/2,dock_box.y-66,w,48);
    shadow(r,24,14,68);frosted(r,24,0x0b1425,180);
    symbol(toast_icon,r.x+17,cy(r)-10,20,0xb9e6fe);trunc_text(r.x+49,cy(r),w-60,M14,WHITE,toast_line);
}
bool desktop_exposed(Rect r){
    if(modal_open||popup||dock_moving||capture_active()||hover.action==ACTION_GRIP||
       (tip_seen&&hover.hint)||hover.owner==OWNER_DOCK||bottom(r)>dock_box.y-21)return false;
    return !toast_until||bottom(r)<=dock_box.y-81;
}
void desktop_draw(void){
    if(video_cinema()){
        video_projection();
        if(recorder_active())recorder_badge(sw-105,12);
        if(capture_active())capture_overlay();
        return;
    }
    shortcuts();draw_windows();bar();dock();files_drag_draw();
    switch(popup){
        case POP_LAUNCH:launcher();break;
        case POP_QUICK:quick();break;
        case POP_DATE:date_menu();break;
        case POP_CONTEXT:context();break;
        case POP_DOCK:dock_menu();break;
        case POP_ALERTS:alerts_draw();break;
        case POP_CLIPBOARD:clipboard_draw();break;
        case POP_FILE:files_menu_draw();break;
        case POP_SPACES:spaces_draw();break;
        case POP_SWITCH:draw_switcher(SWITCH_CHOOSE);break;
    }
    if(capture_active()){capture_overlay();return;}
    if(toast_until)notify_view();else show_hint();
    if(modal_open)draw_prompt();
}
void desktop_tick(void){
    static unsigned net_revision;
    if(net_revision!=net.revision){net_revision=net.revision;dirty=true;}
    if(fs_failed!=was_failed){
        was_failed=fs_failed;
        if(fs_failed)toast(S_WARNING,"Disk kaydı başarısız oldu. Verilerin bellekte.");
    }
    if(toast_until&&now>=toast_until){toast_until=0;dirty=true;}
    if(tooltip_id!=hover.action||tooltip_index!=hover.index||tooltip_owner!=hover.owner){
        tooltip_id=hover.action;tooltip_index=hover.index;tooltip_owner=hover.owner;
        hover_since=now;tip_seen=false;
    }
    if(!tip_seen&&hover.hint&&now-hover_since>580&&!modal_open&&!pointer_buttons&&!toast_until&&!popup)dirty=true;
    if(dock_moving&&now>=dock_time+15)dirty=true;
    windows_tick();apps_tick();
}
static void activate_item(int index){
    if(index<0||index>=match_count)return;
    int v=results[index];set_popup(0);
    if(v<APP_COUNT)launch(v,-1);else view_file(v-APP_COUNT);
}
static void click(Hit h){
    int a=h.action,p=h.index;
    switch(a){
        case SPACES:spaces_begin();break;
        case ALERTS:alerts_open();break;
        case LOCK_SESSION:lock_begin();break;
        case CAPTURE:capture_request(true);break;
        case HOME:set_popup(popup==POP_LAUNCH?0:POP_LAUNCH);break;
        case QUICK:set_popup(popup==POP_QUICK?0:POP_QUICK);break;
        case DATE_MENU:set_popup(popup==POP_DATE?0:POP_DATE);break;
        case TRASH:launch(APP_FILES,FS_TRASH);break;
        case SETUP_NOW:set_popup(0);open_setup();break;
        case OPEN:launch(p,-1);break;
        case DOCK_APP:
            set_popup(0);if(foreground()==p)hide_window(p);else launch(p,-1);break;
        case OPEN_NODE:
            if(p<0)launch(-p-1,-1);
            else if(selected_node==p&&now-node_click<500){selected_node=0;view_file(p);}
            else{selected_node=p;node_click=now;dirty=true;}
            break;
        case SEARCH_ITEM:activate_item(p);break;
        case SWITCH_CHOOSE:switch_pick(p);break;
        case SEARCH_PAGE:sel=clamp(apps_top+p*PAGE_SIZE,0,max(0,match_count-1));dirty=true;break;
        case MEDIA_KEY:player_control(p);break;
        case MEDIA_SEEK:player_seek_percent((pointer_x-h.r.x)*100/max(1,h.r.w));break;
        case SWITCH_THEME:switch_look();break;
        case SWITCH_KBD:switch_layout();break;
        case SWITCH_SOUND:master_mute();break;
        case PREFERENCES:settings_show(p);break;
        case SHOW_DESK:set_popup(0);toggle_desktop();break;
        case POWER:set_popup(0);ask_power();break;
        case OPEN_DAY:calendar_show(today.year,today.month,p);break;
        case CREATE_FOLDER:new_folder(FS_DESK);break;
        case CREATE_NOTE:new_note(FS_DESK);break;
        case CREATE_DOC:office_create(FS_DESK,false);break;
        case CREATE_BOOK:office_create(FS_DESK,true);break;
        case HIDE_ICONS:prefs.show_desktop=!prefs.show_desktop;fs_change();set_popup(0);break;
        case END_MENU:set_popup(0);break;
        case ACTION_BODY:selected_node=0;dirty=true;break;
    }
}
void master_volume(int level){
    level=clamp(level,0,100);
    if(!prefs.muted&&level==master_level())return;
    prefs.master_gain=level+1;prefs.muted=false;
    fs_change();dirty=true;
    logf_("Mixer: level=%d muted=0\n",level);
}
void master_mute(void){
    if(!master_level()){master_volume(50);return;}
    prefs.muted=!prefs.muted;
    if(prefs.muted)music_stop();
    fs_change();dirty=true;
    logf_("Mixer: level=%d muted=%d\n",master_level(),prefs.muted);
}
static bool desktop_key(Event e){
    int k=e.key,m=e.mods,a=foreground();
    if(e.type==EV_KEYUP){
        if(k==KEY_LALT&&popup==POP_SWITCH){switch_pick(-1);return true;}
        if((k==KEY_LMETA||k==KEY_RMETA)&&meta_pressed){meta_pressed=false;set_popup(popup==POP_LAUNCH?0:POP_LAUNCH);}
        return true;
    }
    if(k==KEY_LMETA||k==KEY_RMETA){meta_pressed=true;return true;}
    meta_pressed=false;
    if(k==KEY_BRIGHTER||k==KEY_DIMMER){
        set_light(prefs.light+(k==KEY_BRIGHTER?5:-5));
        char s[48];FMT(s,"Parlaklık   %%%d",prefs.light);
        if(popup!=POP_QUICK)toast(S_SUN,s);
        return true;
    }
    if(k==KEY_LOUDER||k==KEY_QUIETER||k==KEY_MUTE||
       ((m&MOD_META)&&(k==KEY_F10||k==KEY_F11||k==KEY_F12))){
        if(k==KEY_MUTE||k==KEY_F10)master_mute();
        else master_volume((prefs.muted?0:master_level())+((k==KEY_LOUDER||k==KEY_F12)?5:-5));
        char s[40];FMT(s,"Ses   %%%d",master_level());
        if(popup!=POP_QUICK)toast(prefs.muted?S_MUTE:S_SOUND,prefs.muted?"Ses kapalı":s);
        return true;
    }
    if(k==KEY_PLAY_PAUSE||k==KEY_SONG_NEXT||k==KEY_SONG_PREVIOUS){
        int dir=k==KEY_PLAY_PAUSE?0:k==KEY_SONG_NEXT?1:-1;
        if(!video_keys(dir))player_control(dir);
        return true;
    }
    if(k==KEY_TAB&&(m&MOD_META)){if(popup==POP_SPACES)set_popup(0);else spaces_begin();return true;}
    if((m&MOD_META)&&(m&MOD_CTRL)&&(k==KEY_LEFT||k==KEY_RIGHT)){
        set_popup(0);space_go(k==KEY_LEFT?-1:1,!!(m&MOD_SHIFT));return true;
    }
    if(k==KEY_L&&(m&MOD_META)){lock_begin();return true;}
    if(k==KEY_PRINT||(k==KEY_S&&(m&MOD_SHIFT)&&(m&MOD_META))){capture_request(k!=KEY_PRINT||(m&MOD_SHIFT));return true;}
    if(k==KEY_ESC&&(m&MOD_CTRL)&&(m&MOD_SHIFT)){launch(APP_MONITOR,-1);return true;}
    if(popup==POP_SPACES){spaces_input(e,(Hit){0});return true;}
    if(k==KEY_B&&(m&MOD_META)){alerts_open();return true;}
    if(k==KEY_V&&(m&MOD_META)){
        if(video_cinema())video_toggle();
        clipboard_open();return true;
    }
    if(popup==POP_CLIPBOARD){clipboard_input(e,(Hit){0});return true;}
    if(popup==POP_FILE){files_menu_input(e,(Hit){0});return true;}
    if(popup==POP_ALERTS){alerts_input(e,(Hit){0});return true;}
    if(popup==POP_DOCK){dock_input(e,(Hit){0});return true;}
    if(k==KEY_ESC&&!popup&&pointer_buttons){dock_cancel();return true;}
    if(k==KEY_ESC&&popup){set_popup(0);return true;}
    if(k==KEY_SPACE&&(m&MOD_CTRL)){set_popup(popup==POP_LAUNCH?0:POP_LAUNCH);return true;}
    if(popup==POP_QUICK&&windows[APP_PLAYER].open){
        if(k==KEY_SPACE||k==KEY_LEFT||k==KEY_RIGHT){
            player_control(k==KEY_SPACE?0:k==KEY_RIGHT?1:-1);return true;
        }
    }
    if(popup==POP_LAUNCH){
        if(k==KEY_F10&&(m&MOD_SHIFT)&&sel<match_count&&results[sel]<APP_COUNT){
            dock_context(results[sel],sw/2,dock_box.y);return true;
        }
        if(k==KEY_ENTER){activate_item(sel);return true;}
        if(k==KEY_PGDN||k==KEY_PGUP){
            sel=clamp(sel+(k==KEY_PGDN?PAGE_SIZE:-PAGE_SIZE),0,max(0,match_count-1));dirty=true;return true;
        }
        if(k==KEY_DOWN||k==KEY_UP||k==KEY_TAB||((k==KEY_LEFT||k==KEY_RIGHT)&&!*query)){
            int delta=k==KEY_DOWN?LAUNCH_COLS:k==KEY_UP?-LAUNCH_COLS:k==KEY_LEFT?-1:1;
            if(match_count)sel=clamp(sel+delta,0,match_count-1);
            dirty=true;return true;
        }
        if(edit_line(e,query,sizeof query,&caret,&mark_all)){sel=0;results_build();dirty=true;}
        return true;
    }
    if(k==KEY_TAB&&(m&MOD_ALT)){switch_windows(m&MOD_SHIFT?-1:1);return true;}
    if(popup==POP_SWITCH){
        if(k==KEY_LEFT||k==KEY_RIGHT)switch_windows(k==KEY_LEFT?-1:1);
        if(k==KEY_ENTER)switch_pick(-1);
    }
    if(popup)return true;
    if(k==KEY_F4&&(m&MOD_ALT)){if(a>=0)close_app(a);else ask_power();return true;}
    if(k==KEY_F1){launch(APP_GUIDE,-1);return true;}
    if(k==KEY_F2&&a<0&&!payload->installed){open_setup();return true;}
    if(k==KEY_F11&&a>=0){
        if(a!=APP_VIDEO||!video_toggle())maximize(a);
        return true;
    }
    if(k==KEY_T&&(m&MOD_CTRL)&&(m&MOD_ALT)){launch(APP_TERM,-1);return true;}
    if(m&MOD_META){
        if((m&MOD_CTRL)&&(k==KEY_EQUAL||k==KEY_MINUS||k==KEY_0)){
            display_change(k==KEY_0?minimum_scale():screen_scale+(k==KEY_EQUAL?25:-25));
            char buf[42];FMT(buf,"Arayüz ölçeği   %%%d",screen_scale);toast(S_MONITOR,buf);
            return true;
        }
        if(k>=KEY_1&&k<=KEY_0){dock_shortcut(k-KEY_1);return true;}
        switch(k){
            case KEY_E:launch(APP_FILES,FS_ROOT);break;case KEY_I:settings_show((m&MOD_SHIFT)?PREF_GLASS:PREF_LOOK);break;
            case KEY_D:toggle_desktop();break;case KEY_T:launch(APP_TERM,-1);break;
            case KEY_N:launch(APP_NOTES,-1);break;case KEY_A:set_popup(POP_QUICK);break;
            case KEY_LEFT:snap(a,-1);break;case KEY_RIGHT:snap(a,1);break;
            case KEY_UP:maximize(a);break;case KEY_DOWN:hide_window(a);break;
            case KEY_SPACE:switch_layout();break;
        }
        return true;
    }
    if(a<0&&selected_node&&k==KEY_ENTER){view_file(selected_node);return true;}
    if(a<0&&k==KEY_ENTER){set_popup(POP_LAUNCH);return true;}
    if(a<0&&e.ch>=32&&!(m&(MOD_ALT|MOD_CTRL))){
        set_popup(POP_LAUNCH);edit_line(e,query,sizeof query,&caret,&mark_all);results_build();return true;
    }
    return false;
}
static void quick_slider(Hit h,int x){
    int value=clamp(x-h.r.x-7,0,h.r.w-14),width=h.r.w-14;
    if(h.action==BRIGHT)set_light(20+80*value/width);
    else master_volume((100*value+width/2)/width);
}
void desktop_input(Event e,Hit h){
    if(modal_open){prompt_input(e,h);return;}
    if(video_cinema()&&e.type!=EV_KEYUP)video_wake();
    if(e.type==EV_KEY||e.type==EV_KEYUP){
        if(!desktop_key(e)&&foreground()>=0)app_input(foreground(),e,(Hit){.owner=foreground()});
        return;
    }
    if(popup==POP_SPACES){spaces_input(e,h);return;}
    if(popup==POP_FILE&&h.owner==OWNER_POP){files_menu_input(e,h);return;}
    if(popup==POP_ALERTS&&h.owner==OWNER_POP){alerts_input(e,h);return;}
    if(popup==POP_CLIPBOARD&&h.owner==OWNER_POP){clipboard_input(e,h);return;}
    if(popup==POP_DOCK&&h.owner==OWNER_POP){dock_input(e,h);return;}
    if(e.type==EV_PRESS&&h.owner==OWNER_DOCK&&h.action==DOCK_APP&&e.button==1){
        if(popup)set_popup(0);
        dock_grab(h.index,e);return;
    }
    if(e.type==EV_MOVE){
        if(dock_move(e))return;
        if(pressed.owner==OWNER_POP&&(pressed.action==BRIGHT||pressed.action==VOLUME))quick_slider(pressed,e.x);
        else windows_move(e);
        return;
    }
    if(e.type==EV_PRESS&&popup&&h.owner!=OWNER_POP){
        if(h.owner!=OWNER_BAR&&h.owner!=OWNER_DOCK){set_popup(0);pressed=(Hit){.owner=OWNER_NONE};return;}
    }
    if(e.type==EV_PRESS&&h.owner==OWNER_POP&&(h.action==BRIGHT||h.action==VOLUME)){quick_slider(h,e.x);return;}
    if(h.owner>=0){windows_event(e,h);return;}
    if(e.type==EV_SCROLL&&popup==POP_LAUNCH){
        sel=clamp(sel+(e.scroll>0?5:-5),0,max(0,match_count-1));dirty=true;
    }
    if(e.type!=EV_RELEASE)return;
    if(e.button==2&&h.owner==OWNER_DOCK&&(h.action==DOCK_APP||h.action==HOME)){
        dock_context(h.index,cx(h.r),dock_box.y);
    }else if(e.button==2&&popup==POP_LAUNCH&&h.owner==OWNER_POP&&h.action==SEARCH_ITEM&&
             h.index>=0&&h.index<match_count&&results[h.index]<APP_COUNT){
        dock_context(results[h.index],e.x,e.y);
    }else if(e.button==2&&h.owner==OWNER_DESKTOP){
        menu_x=clamp(e.x,10,sw-258);menu_y=clamp(e.y,TOPBAR+6,sh-CONTEXT_H-14);set_popup(POP_CONTEXT);
    }else if(e.button==1)click(h);
}
