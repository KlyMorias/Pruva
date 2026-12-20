#include "sound.h"
#include "dates.h"
#include "alerts.h"
#include "picker.h"

static int year,month,day;
enum {PREV=1,FORWARD,TODAY,DAY,ADD,REMOVE,ENTRY,EDIT,IMPORT,EXPORT,SAVE,REPEAT};
static int calendar_index=-1,reminders[MAX_EVENTS],num,first,visible=2;
static u64 fired[MAX_EVENTS];
static int order(int id){
    int t=agenda_time(state.reminders[id].text);
    return t<0?1440:t;
}
static int list_events(void){
    num=0;
    for(int i=0;i<MAX_EVENTS;i++){
        Reminder *r=state.reminders+i;
        if(!agenda_match(r,prefs.event_rule[i],year,month,day))continue;
        int j=num++;
        while(j&&order(reminders[j-1])>order(i)){reminders[j]=reminders[j-1];j--;}
        reminders[j]=i;
    }
    int at=0;
    for(int i=0;i<num;i++)if(reminders[i]==calendar_index)at=i;
    calendar_index=num?reminders[at]:-1;
    first=clamp(first,max(0,at-visible+1),min(at,max(0,num-visible)));
    return at;
}
static void choose_event(int direction){
    int at=list_events();
    if(num)calendar_index=reminders[clamp(at+direction,0,num-1)];
    dirty=true;
}
static const char *weekday[]={"Pzt","Sal","Çar","Per","Cum","Cmt","Paz"};
void draw_month(Rect r,int y,int m,int pick,int action){
    int n=month_days(y,m),start=day_of_week(y,m,1);
    int cw=r.w/7,ch=(r.h-28)/6;
    int x=r.x+(r.w-cw*7)/2;
    for(int j=0;j<7;j++)center(x+j*cw+cw/2,r.y+9,B12,j>4?th.accent:th.subtle,weekday[j]);
    int rad=min(22,(ch-4)/2);
    for(int i=1;i<=n;i++){
        int cell=start+i-1;
        Rect b=box(x+cell%7*cw,r.y+28+cell/7*ch,cw,ch);
        bool selected=i==pick,current=today.year==y&&today.month==m&&today.day==i;
        bool has=fs_event(y,m,i)>=0;
        if(selected||is_hot(action,i))circle(cx(b),cy(b),rad,selected?th.accent:th.hover,255);
        if(current&&!selected)border(box(cx(b)-rad,cy(b)-rad,rad*2,rad*2),rad,th.accent,238);
        char buf[8];FMT(buf,"%d",i);
        center(cx(b),cy(b)-(has?2:0),selected?B14:M14,selected?WHITE:th.ink,buf);
        if(has)circle(cx(b),cy(b)+rad-4,2,selected?WHITE:th.accent,255);
        hit(b,action,i);
    }
}
void calendar_begin(int arg){
    calendar_idle();
    calendar_index=-1;first=0;
    if(arg>=19000101&&arg<=21991231){
        year=arg/10000;month=clamp(arg/100%100,1,12);day=clamp(arg%100,1,month_days(year,month));
    }else{
        year=today.year;month=today.month;day=today.day;
        if(arg>=FS_FIRST&&arg<FS_MAX&&node(arg)&&node(arg)->type==NODE_ICAL)calendar_preview(arg);
    }
}
void calendar_show(int y,int m,int d){launch(APP_CALENDAR,y*10000+m*100+d);}
void calendar_changed(int id,bool jump){
    if(id<0||id>=MAX_EVENTS)return;
    fired[id]=0;
    Reminder *r=&state.reminders[id];
    if(jump){year=r->year;month=r->month;day=r->day;first=0;}
    if(agenda_match(r,prefs.event_rule[id],year,month,day))calendar_index=id;
    dirty=true;
}
static bool delete_event(int id,const char *s){
    (void)s;
    if(id<0||id>=MAX_EVENTS)return false;
    Reminder r=state.reminders[id];
    if(fs_write_event(id,r.year,r.month,r.day,"")<0)return false;
    fired[id]=0;calendar_index=-1;dirty=true;
    logf_("Calendar: removed id=%d\n",id);return true;
}
static void remove_note(void){
    list_events();
    if(calendar_index<0)return;
    bool series=RECURRENCE(prefs.event_rule[calendar_index]);
    confirm_action(series?"Tekrarlanan etkinliği sil":"Etkinliği sil",
                   series?"Bu etkinliğin tüm tekrarları takvimden silinecek.":"Bu takvim kaydı silinecek.",
                   series?"Tümünü sil":"Sil",calendar_index,delete_event);
}
static void edit_event(bool add){
    list_events();
    calendar_edit(add?-1:calendar_index,(Date){.year=year,.month=month,.day=day},0);
}
void calendar_draw(Rect r){
    if(calendar_sheet()){calendar_form(r);return;}
    int x=r.x+24,y=r.y+23,w=r.w-48;
    int side=clamp(w/3,204,276),cw=w-side-20;
    char m[72];FMT(m,"%s %d",months[month-1],year);
    text(x+4,y+19,B22,th.ink,m);
    tool(box(x+cw-165,y+1,34,34),PREV,0,S_LEFT,"Önceki ay",false);
    btn(box(x+cw-126,y,83,36),TODAY,0,"Bugün",0,false,false);
    tool(box(x+cw-38,y+1,34,34),FORWARD,0,S_RIGHT,"Sonraki ay",false);
    draw_month(box(x,y+58,cw,r.h-152),year,month,day,DAY);
    int base=bottom(r)-61;
    tool(box(x,base,38,38),IMPORT,0,S_FOLDER,"Takvim dosyası aç · Ctrl + O",false);
    tool(box(x+43,base,38,38),SAVE,0,S_SAVE,"ICS olarak kaydet · Ctrl + S",false);
    tool(box(x+86,base,38,38),EXPORT,0,S_ARROWS,"Takvimi dışa aktar · Ctrl + E",false);
    int total=0;
    for(int i=0;i<MAX_EVENTS;i++)if(*state.reminders[i].text)total++;
    FMT(m,"%d / %d etkinlik",total,MAX_EVENTS);
    endtext(x+cw-5,base+19,M13,th.subtle,m);
    Rect b=box(x+cw+20,y,side,r.h-46);
    liquid_control(b,22,false);
    int left=b.x+16;
    text(left,b.y+26,B14,th.subtle,days[day_of_week(year,month,day)]);
    FMT(m,"%d %s",day,months[month-1]);
    text(left,b.y+57,B22,th.ink,m);
    fill(box(left,b.y+81,side-32,1),th.faint,55);
    visible=max(1,(b.h-161)/74);
    list_events();
    if(num){
        FMT(m,"%d",num);endtext(right(b)-18,b.y+27,B13,th.subtle,m);
        for(int i=0;i<visible&&i+first<num;i++){
            int id=reminders[i+first],row_y=b.y+93+74*i;
            Rect row=box(b.x+10,row_y,side-20,69);
            bool active=calendar_index==id;
            rounded(row,13,active?th.selected:th.card,active?255:is_hot(ENTRY,id)?233:170);
            const char *note=state.reminders[id].text;
            int t=agenda_time(note);
            if(t>=0)FMT(m,"%02d:%02d",t/60,t%60);else COPY(m,"Gün boyu");
            u8 rule=prefs.event_rule[id];
            Color ink=calendar_dot(EVENT_COLOR(rule));
            symbol(t>=0&&ALERT_TIME(rule)!=SILENT?S_BELL:S_CALENDAR,row.x+11,row.y+10,16,ink);
            text(row.x+32,row.y+18,B13,th.ink,m);
            trunc_text(row.x+12,row.y+38,row.w-22,M14,th.ink,t>=0&&note[5]?note+6:note);
            char rule_text[84];
            FMT(rule_text,"%s%s%s",periods[RECURRENCE(rule)],t<0?"":"  ·  ",t<0?"":warnings[ALERT_TIME(rule)]);
            trunc_text(row.x+12,row.y+56,row.w-22,M12,th.subtle,rule_text);
            tip(row,ENTRY,id,note);
            if(active){
                tool(box(right(row)-66,row.y+3,30,29),EDIT,0,S_PEN,"Düzenle · Enter",false);
                tool(box(right(row)-35,row.y+3,30,29),REMOVE,0,S_TRASH,"Etkinliği sil",false);
            }
        }
        if(num>visible){
            int h=74*visible-6,l=max(14,h*visible/num);
            rounded(box(right(b)-7,b.y+94+(h-l)*first/(num-visible),3,l),1,th.faint,138);
        }
    }else{
        symbol(S_CALENDAR,left,b.y+108,24,th.faint);
        paragraph(left,b.y+160,side-32,R14,th.subtle,21,"Bu gün için etkinlik yok. Saat ekleyerek bildirim alabilirsin.");
    }
    btn(box(left,bottom(b)-57,side-32,40),ADD,0,"Etkinlik ekle",S_PLUS,true,false);
}
static void change_month(int delta){
    int index=clamp(year*12+month-1+delta,1900*12,2199*12+11);
    year=index/12;month=index%12+1;day=min(day,month_days(year,month));dirty=true;
}
void calendar_event(Event e,Hit h){
    if(calendar_sheet()){calendar_input(e,h);return;}
    if(e.type==EV_SCROLL){
        if(h.action==ENTRY||h.action==EDIT||h.action==REMOVE)choose_event(e.scroll);
        else change_month(e.scroll>0?1:-1);
        return;
    }
    if(e.type==EV_KEY){
        if(e.mods&MOD_CTRL){
            if(e.key==KEY_O){picker_open(APP_CALENDAR,NODE_ICAL,FS_DOCS);return;}
            if(e.key==KEY_S||e.key==KEY_E){
                list_events();
                bool single=e.mods&MOD_SHIFT;
                if(single&&calendar_index<0){toast(S_INFO,"Önce bir etkinlik seç.");return;}
                calendar_export(single?calendar_index:-1,e.key==KEY_E);return;
            }
        }
        if(e.key==KEY_R){
            list_events();
            if(calendar_index>=0)calendar_edit(calendar_index,agenda_start(state.reminders+calendar_index),1);
            return;
        }
        if(e.key==KEY_TAB){choose_event(e.mods&MOD_SHIFT?-1:1);return;}
        if(e.key==KEY_N&&(e.mods&MOD_CTRL)){edit_event(true);return;}
        if(e.key==KEY_DELETE){remove_note();return;}
        if(e.key==KEY_HOME){calendar_begin(-1);dirty=true;return;}
        int d=e.key==KEY_UP?-7:e.key==KEY_DOWN?7:e.key==KEY_LEFT?-1:e.key==KEY_RIGHT?1:0;
        if(d){
            int next=day+d,n=month_days(year,month);
            if(next<1){change_month(-1);day=month_days(year,month)+next;}
            else if(next>n){change_month(1);day=next-n;}
            else day=next;
            dirty=true;
        }
        if(e.key==KEY_PGUP||e.key==KEY_PGDN)change_month(e.key==KEY_PGUP?-1:1);
        if(e.key==KEY_ENTER)edit_event(!!(e.mods&MOD_CTRL));
        return;
    }
    if(e.type!=EV_RELEASE||e.button!=1)return;
    dirty=true;
    switch(h.action){
        case IMPORT:picker_open(APP_CALENDAR,NODE_ICAL,FS_DOCS);break;
        case SAVE:case EXPORT:calendar_export(-1,h.action==EXPORT);break;
        case PREV:change_month(-1);break;
        case FORWARD:change_month(1);break;
        case TODAY:calendar_begin(-1);break;
        case DAY:day=h.index;break;
        case ADD:edit_event(true);break;
        case EDIT:edit_event(false);break;
        case ENTRY:calendar_index=h.index;break;
        case REMOVE:remove_note();break;
    }
}

enum { MODE=1,RUN,RESET,ADJUST,PRESET,SHOW_CAL };
static int mode;
static u64 watch_ms,watch_start,timer_end,timer_left,requested_ms=300000;
static bool running,countdown;
static u64 next_update;
void clockapp_begin(int arg){mode=clamp(arg,0,2);}
/* Deadlines belong to the session rather than the clock window.
 * On a warm lock only sound and the private history are updated. */
void time_service(void){
    static u64 check;
    if(now>=check){
        check=now+300;
        static int last_minute,zone;
        int current=agenda_number(today.year,today.month,today.day)*1440+today.hour*60+today.minute;
        int distance=current-last_minute;
        int tolerance=zone==prefs.timezone&&distance>1&&distance<=16?distance-1:0;
        zone=prefs.timezone;last_minute=current;
        for(int i=0;i<MAX_EVENTS;i++){
            Reminder *r=&state.reminders[i];
            Date due;
            u8 style=prefs.event_rule[i];
            if(!*r->text||!agenda_alert(r,style,today,tolerance,&due))continue;
            u64 stamp=(due.year*10000ull+due.month*100+due.day)*1440+due.hour*60+due.minute;
            if(fired[i]==stamp)continue;
            fired[i]=stamp;
            char message[144];
            if(ALERT_TIME(style)==ONE_DAY)FMT(message,"Yarın %s",r->text);
            else if(ALERT_TIME(style))FMT(message,"%d dk sonra  ·  %s",advance_minutes[ALERT_TIME(style)],r->text);
            else COPY(message,r->text);
            sound_play(988,470);calendar_alert(due,message);
            logf_("Calendar: fired id=%d date=%04d%02d%02d\n",i,due.year,due.month,due.day);
        }
    }
    if(countdown&&now>=timer_end){
        countdown=false;timer_left=0;
        sound_play(784,550);toast(S_CLOCK,"Süre doldu.");dirty=true;
        logf_("Timer: elapsed\n");
    }
}
void clockapp_tick(void){
    if(now>=next_update&&foreground()==APP_CLOCK){
        if(!mode||running||countdown)dirty=true;
        next_update=now+(mode==1&&running?100:500);
    }
}
static void timer_string(char *s,int cap,u64 ms,bool tenths){
    u64 t=ms/1000;
    if(tenths)fmt(s,cap,"%02lu:%02lu:%02lu,%lu",t/3600,t/60%60,t%60,ms/100%10);
    else fmt(s,cap,"%02lu:%02lu:%02lu",t/3600,t/60%60,t%60);
}
void clockapp_draw(Rect r){
    Rect strip=box(r.x+24,r.y+20,r.w-48,42);
    rounded(strip,12,th.field,255);
    const char *labels[]={"Saat","Kronometre","Sayaç"};
    for(int i=0;i<3;i++)chip(box(strip.x+i*strip.w/3+3,strip.y+3,strip.w/3-5,36),MODE,i,labels[i],mode==i);
    int x=cx(r),y=r.y+69+(r.h-68)/2;
    char buf[96];
    if(!mode){
        clock_text(buf,sizeof buf,today,true);center(x,y-47,H62,th.ink,buf);
        FMT(buf,"%d %s %d  ·  %s",today.day,months[today.month-1],today.year,days[day_of_week(today.year,today.month,today.day)]);
        center(x,y+19,M17,th.subtle,buf);
        btn(box(x-92,y+63,184,40),SHOW_CAL,0,"Takvimi aç",S_CALENDAR,false,false);return;
    }
    bool active=mode==1?running:countdown;
    u64 value=mode==1?watch_ms+(running?now-watch_start:0):countdown?(timer_end>now?timer_end-now:0):timer_left?timer_left:requested_ms;
    timer_string(buf,sizeof buf,value+(mode==2&&countdown?999:0),mode==1);
    center(x,y-66,mode==1?H48:H54,th.ink,buf);
    if(mode==2){
        tool(box(x-189,y-86,40,40),ADJUST,-60,S_MINIMIZE,"Bir dakika azalt",false);
        tool(box(x+149,y-86,40,40),ADJUST,60,S_PLUS,"Bir dakika ekle",false);
        Rect bar=box(x-143,y-13,286,6);rounded(bar,3,th.line,255);
        bar.w=clamp(value*bar.w/requested_ms,0,bar.w);rounded(bar,3,th.accent,255);
        int secs[]={10,60,300,1500};const char *names[]={"10 sn","1 dk","5 dk","25 dk"};
        for(int i=0;i<4;i++)chip(box(x-160+i*80,y+7,76,33),PRESET,secs[i],names[i],requested_ms==secs[i]*1000u);
    }else center(x,y+8,M15,th.subtle,running?"Ölçüm sürüyor":watch_ms?"Duraklatıldı":"Geçen süre");
    btn(box(x-147,y+61,141,44),RESET,0,"Sıfırla",S_REFRESH,false,false);
    btn(box(x+6,y+61,141,44),RUN,0,active?"Duraklat":"Başlat",active?S_PAUSE:S_PLAY,true,false);
}
void clockapp_event(Event e,Hit h){
    int a=e.type==EV_RELEASE&&e.button==1?h.action:e.type==EV_KEY&&e.key==KEY_SPACE?RUN:0;
    if(e.type==EV_KEY&&e.key>=KEY_1&&e.key<=KEY_3){mode=e.key-KEY_1;dirty=true;return;}
    if(e.type==EV_KEY&&mode==2&&e.key==KEY_T){requested_ms=10000;timer_left=0;countdown=false;dirty=true;return;}
    if(!a)return;
    dirty=true;
    switch(a){
        case MODE:mode=h.index;break;
        case SHOW_CAL:calendar_show(today.year,today.month,today.day);break;
        case PRESET:countdown=false;timer_left=0;requested_ms=h.index*1000;break;
        case ADJUST:countdown=false;timer_left=0;requested_ms=clamp((int)requested_ms+h.index*1000,1000,359999000);break;
        case RUN:
            if(mode==1){
                if(!running)watch_start=now;else watch_ms+=now-watch_start;
                running=!running;
            }else if(mode==2){
                if(!countdown)timer_end=now+(timer_left?timer_left:requested_ms);
                else timer_left=timer_end>now?timer_end-now:0;
                countdown=!countdown;logf_("Timer: running=%d\n",countdown);
            }
            break;
        case RESET:
            if(mode==1){running=false;watch_ms=0;}
            else{countdown=false;timer_left=0;}
            break;
    }
}
