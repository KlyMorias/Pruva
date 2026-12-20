/* Notification history is private to the in-memory session. Only the
 * user's quiet-mode preference is persistent. Do not log message text. */
#include "apps.h"
#include "alerts.h"
enum { ALERT_CAP=32 };
enum { CLEAR=1,QUIET,OPEN,DISMISS,END };
typedef struct {
    int icon;
    Date occurrence;
    Date date;
    u64 when;
    char text[176];
} Notice;
static Notice entries[ALERT_CAP];
static int total,unseen,selected,top,visible=4;

int alerts_new(void){return unseen;}
bool alerts_post(int icon,const char *text){
    bool urgent=icon==S_WARNING||icon==S_CLOCK||icon==S_CALENDAR;
    bool transient=icon==S_SOUND||icon==S_MUTE||icon==S_KEYBOARD||icon==S_MONITOR;
    if(!transient&&text&&*text){
        bool same=total>0&&icon==entries[0].icon&&now-entries[0].when<5000&&!strcmp(text,entries[0].text);
        if(!same){
            total=min(total+1,ALERT_CAP);
            memmove(entries+1,entries,(total-1)*sizeof(Notice));
            if(popup==POP_ALERTS)selected=min(selected+1,total-1);
            else unseen=min(total,unseen+1);
        }
        entries[0]=(Notice){.date=today,.icon=icon,.when=now};
        COPY(entries[0].text,text);
        dirty=true;
    }
    return (!prefs.quiet||urgent||transient)&&ui_mode!=MODE_LOCKED;
}
void calendar_alert(Date occurrence,const char *message){
    toast(S_CALENDAR,message);
    if(total&&entries[0].icon==S_CALENDAR)entries[0].occurrence=occurrence;
}
void alerts_open(void){
    if(popup==POP_ALERTS){set_popup(0);return;}
    unseen=selected=top=0;set_popup(POP_ALERTS);
    logf_("Alerts: showing=%d quiet=%u\n",total,prefs.quiet);
}
static void quiet(void){
    prefs.quiet=!prefs.quiet;fs_change();dirty=true;
    logf_("Alerts: quiet=%u\n",prefs.quiet);
}
static void dismiss(int id){
    if(id<0||id>=total)return;
    total--;
    memmove(entries+id,entries+id+1,(total-id)*sizeof(Notice));
    entries[total]=(Notice){0};dirty=true;
    logf_("Alerts: remaining=%d\n",total);
}
static void clear(void){
    memset(entries,0,sizeof entries);
    total=unseen=top=selected=0;dirty=true;
    logf_("Alerts: cleared\n");
}
static void activate(int id){
    if(id<0||id>=total)return;
    Notice *n=entries+id;
    if(n->icon==S_CALENDAR){
        Date d=n->occurrence.year?n->occurrence:n->date;
        calendar_show(d.year,d.month,d.day);
    }
    else if(n->icon==S_CLOCK)launch(APP_CLOCK,2);
    else if(n->icon==S_CAPTURE)launch(APP_FILES,FS_PICTURES);
    else if(n->icon==S_DISK)settings_show(PREF_STORAGE);
    else {selected=id;dirty=true;}
}
static const char *title(int icon){
    switch(icon){
        case S_CALENDAR:return "Takvim";
        case S_CLOCK:return "Saat";
        case S_WARNING:return "Uyarı";
        case S_CAPTURE:return "Ekran görüntüsü";
        case S_DOWNLOAD:return "İndirme";
        case S_DISK:return "Depolama";
        default:return "Pruva";
    }
}
void alerts_draw(void){
    owner=OWNER_POP;
    Rect p=box(sw-420,TOPBAR+10,406,min(560,sh-TOPBAR-23));
    panel(p,29,true);hit(p,ACTION_BODY,0);
    int x=p.x+18,y=p.y+31,w=p.w-36;
    text(x+4,y,B20,th.ink,"Bildirimler");
    if(total)tool(box(right(p)-101,y-17,36,34),CLEAR,0,S_TRASH,"Tümünü temizle · Ctrl + Delete",false);
    tool(box(right(p)-58,y-17,36,34),END,0,S_CLOSE,"Kapat · Esc",false);
    Rect q=box(x,y+23,w,62);
    liquid_control(q,20,is_hot(QUIET,0));
    symbol(S_SLEEP,x+14,cy(q)-11,22,th.dark?th.ink:th.accent);
    text(x+47,cy(q)-10,B14,th.ink,"Rahatsız etme");
    text(x+47,cy(q)+11,M12,th.subtle,prefs.quiet?"Yalnızca alarm ve önemli uyarılar":"Tüm bildirimleri göster");
    toggle(box(right(q)-64,q.y,48,q.h),QUIET,0,prefs.quiet);
    hit(q,QUIET,0);
    y=bottom(q)+14;
    int footer=bottom(p)-28;
    visible=max(1,(footer-y-10)/78);
    selected=clamp(selected,0,max(0,total-1));
    top=clamp(top,max(0,selected-visible+1),min(selected,max(0,total-visible)));
    if(!total){
        int mid=(y+footer)/2;
        symbol(S_BELL,cx(p)-18,mid-55,36,th.faint);
        center(cx(p),mid+7,B16,th.ink,"Yeni bildirim yok");
        center(cx(p),mid+34,M13,th.subtle,"Hatırlatmalar ve kayıt uyarıları burada görünür.");
    }
    for(int i=0;i<visible&&top+i<total;i++){
        int id=top+i;Notice *n=entries+id;
        Rect r=box(x,y+i*78,w,70);
        bool active=selected==id;
        rounded(r,17,active?th.card:th.surface,active?222:153);
        border(r,17,active?th.accent:th.line,active?137:95);
        hit(r,OPEN,id);
        symbol(n->icon,r.x+13,r.y+12,19,n->icon==S_WARNING?th.bad:th.dark?th.ink:th.accent);
        text(r.x+40,r.y+22,B13,th.ink,title(n->icon));
        char time[36];FMT(time,"%02d.%02d   %02d:%02d",n->date.day,n->date.month,n->date.hour,n->date.minute);
        endtext(right(r)-48,r.y+22,M12,th.subtle,time);
        tool(box(right(r)-39,r.y+5,32,31),DISMISS,id,S_CLOSE,"Kaldır · Delete",false);
        trunc_text(r.x+15,r.y+48,r.w-28,M13,th.ink,n->text);
    }
    if(total>visible){
        int height=visible*78-5,thumb=max(20,height*visible/total);
        rounded(box(right(p)-11,y+top*(height-thumb)/(total-visible),4,thumb),2,th.faint,150);
    }
    text(x+6,footer,M12,th.subtle,"Bu oturum   ·   Win + B");
    char count[36];FMT(count,"%d bildirim",total);
    endtext(x+w-5,footer,B12,th.subtle,count);
}
void alerts_input(Event e,Hit h){
    if(e.type==EV_KEY){
        if(e.key==KEY_ESC)set_popup(0);
        if(e.key==KEY_SPACE)quiet();
        if(e.key==KEY_ENTER)activate(selected);
        if(e.key==KEY_DELETE){
            if(e.mods&MOD_CTRL)clear();else dismiss(selected);
        }
        if(e.key==KEY_UP)selected--;
        if(e.key==KEY_DOWN)selected++;
        if(e.key==KEY_PGUP)selected-=visible;
        if(e.key==KEY_PGDN)selected+=visible;
        if(e.key==KEY_HOME)selected=0;
        if(e.key==KEY_END)selected=total-1;
        dirty=true;
    }
    if(e.type==EV_SCROLL){selected+=e.scroll;dirty=true;}
    if(e.type==EV_RELEASE&&e.button==1)switch(h.action){
        case CLEAR:clear();break;
        case END:set_popup(0);break;
        case QUIET:quiet();break;
        case DISMISS:dismiss(h.index);break;
        case OPEN:activate(h.index);break;
    }
}
