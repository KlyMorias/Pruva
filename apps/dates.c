/* Explicit save/cancel and a detached import preview. No changes to the
 * live calendar are made by drawing a window or opening a file. */
#include "dates.h"
#include "picker.h"
static struct {
    int mode,id,field,at;
    u8 rule;
    bool all;
    Date date;
    char text[112],error[116];
    u32 revision;
    int top,visible,free;
    AgendaImport imported;
} form;
enum { CANCEL=1,ACCEPT,TEXT,PERIOD,ALARM,TINT,UP,DOWN };
const char *const periods[PERIODS]={"Bir kez","Her gün","Hafta içi","Haftalık","İki haftada bir","Aylık","Yıllık","Hafta sonu"};
const char *const warnings[ALARMS]={"Saatinde","5 dk önce","10 dk önce","15 dk önce","30 dk önce","1 sa önce","1 gün önce","Kapalı"};
Color calendar_dot(int index){
    const Color c[]={th.accent,th.dark?0x5ee2ae:0x0a8662,th.dark?0xffb16d:0xc85514,th.dark?0xd7a3ff:0x8c42bb};
    return c[index&3];
}
int calendar_sheet(void){return form.mode;}
void calendar_idle(void){memset(&form,0,sizeof form);dirty=true;}
void calendar_edit(int id,Date date,int field){
    calendar_idle();
    form.mode=CAL_EDIT;form.id=id;form.date=date;form.field=field;
    if(id>=0){
        const Reminder *r=state.reminders+id;
        COPY(form.text,r->text);form.rule=prefs.event_rule[id];
        form.at=strlen(form.text);form.all=true;form.date=agenda_start(r);
    }
}
static void error(const char *message){COPY(form.error,message);dirty=true;}
static void commit(void){
    Date d=form.date;
    int t=agenda_time(form.text);
    if(t==-2){error("Saati 00:00 ile 23:59 arasında yaz.");return;}
    const char *what=t>=0&&form.text[5]?form.text+6:form.text;
    while(*what==' ')what++;
    if(!*what||(t>=0&&!form.text[5])){error("Bir etkinlik adı yaz.");return;}
    if(strlen(form.text)>=sizeof state.reminders[0].text){error("Başlık ve saat en çok 95 bayt olabilir.");return;}
    if(t<0)form.rule=event_style(RECURRENCE(form.rule),0,EVENT_COLOR(form.rule));
    int id=fs_write_event(form.id,d.year,d.month,d.day,form.text);
    if(id<0){error("Takvimde boş yer kalmadı.");return;}
    prefs.event_rule[id]=form.rule;
    logf_("Calendar: saved id=%d scheduled=%d repeat=%d lead=%d\n",id,t>=0,RECURRENCE(form.rule),ALERT_TIME(form.rule));
    calendar_idle();calendar_changed(id,false);
}
static bool already_saved(const Reminder *r,u8 rule){
    for(int i=0;i<MAX_EVENTS;i++){
        Reminder *a=state.reminders+i;
        if(*a->text&&a->year==r->year&&a->month==r->month&&a->day==r->day&&
           RECURRENCE(prefs.event_rule[i])==RECURRENCE(rule)&&!strcmp(a->text,r->text))return true;
    }
    return false;
}
void calendar_preview(int id){
    calendar_idle();
    const Node *n=node(id);
    if(!n||n->type!=NODE_ICAL||fs_child(FS_TRASH,id)||n->len>ICAL_MAX){
        toast(S_WARNING,"Takvim dosyası açılamadı.");return;
    }
    const u8 *src=fs_data(id);
    AgendaImport *plan=&form.imported;
    int status=ical_parse(src,n->len,prefs.timezone,plan);
    if(status){
        toast(S_WARNING,status==ICAL_FULL?"Dosya 64 etkinlik sınırını aşıyor. Hiçbiri eklenmedi.":
              status==ICAL_LIMIT?"Tekrar aralığı çok geniş.":"Geçerli bir iCalendar dosyası seç.");return;
    }
    int count=0;
    for(int i=0;i<plan->count;i++){
        if(already_saved(plan->events+i,plan->rules[i])){plan->duplicates++;continue;}
        plan->events[count]=plan->events[i];plan->rules[count++]=plan->rules[i];
    }
    plan->count=count;
    for(int i=0;i<MAX_EVENTS;i++)if(!*state.reminders[i].text)form.free++;
    form.id=id;form.revision=file_revision[id];form.mode=CAL_PREVIEW;
    logf_("Calendar: preview add=%d duplicates=%d skipped=%d reduced=%d\n",
        count,plan->duplicates,plan->skipped,plan->simplified);
}
static void accept(void){
    AgendaImport *plan=&form.imported;
    if(!plan->count){calendar_idle();return;}
    if(!node(form.id)||file_revision[form.id]!=form.revision||fs_child(FS_TRASH,form.id)){
        error("Kaynak değişti. Dosyayı yeniden aç.");return;
    }
    int free[MAX_EVENTS],slots=0;
    for(int i=0;i<MAX_EVENTS;i++)if(!*state.reminders[i].text)free[slots++]=i;
    if(slots<plan->count){error("Tüm etkinlikler için yeterli boş yer yok.");return;}
    for(int i=0;i<plan->count;i++)if(already_saved(plan->events+i,plan->rules[i])){
        error("Takvim değişti. Dosyayı yeniden aç.");return;
    }
    for(int i=0;i<plan->count;i++){
        state.reminders[free[i]]=plan->events[i];
        prefs.event_rule[free[i]]=plan->rules[i];
        calendar_changed(free[i],i==0);
    }
    fs_change();
    char msg[88];FMT(msg,"%d etkinlik eklendi.",plan->count);
    logf_("Calendar: imported=%d\n",plan->count);
    calendar_idle();
    if(volume&&!fs_save())toast(S_WARNING,"Etkinlikler bellekte. Disk kaydı başarısız.");
    else toast(S_CHECK,msg);
}
static const char *write_file(int event,int dir,const char *s,int *out){
    char name[FS_NAME];COPY(name,s);
    if(!name_suffix(s,".ics")){
        if(strchr(s,'.')||strlen(s)>FS_NAME-5)return "ICS uzantısı kullan.";
        CAT(name,".ics");
    }
    if(fs_lookup(dir,name)>=0)return "Bu ad kullanılıyor.";
    char *text=page_acquire(ICAL_OUTPUT);
    if(!text)return "Bellek yetersiz.";
    int size=ical_write(state.reminders,prefs.event_rule,event,get_date(0),text,ICAL_OUTPUT);
    int id=size?fs_create(dir,NODE_ICAL,name):-1;
    bool ok=id>=0&&fs_write(id,text,size);
    page_release(text);
    if(!ok){
        if(id>=0){fs_trash(id);fs_remove(id);}
        return size?"Dosya oluşturulamadı.":"Aktarılacak etkinlik bulunamadı.";
    }
    *out=id;
    logf_("Calendar: exported id=%d bytes=%d selected=%d\n",id,size,event);
    return NULL;
}
static const char *save_as(int event,int dir,const char *s){
    int id=-1;
    const char *msg=write_file(event,dir,s,&id);
    if(msg)return msg;
    if(volume&&!fs_save())toast(S_WARNING,"Takvim dosyası bellekte. Disk kaydı başarısız.");
    else toast(S_CHECK,"Takvim dosyası kaydedildi.");
    return NULL;
}
void calendar_export(int id,bool send){
    bool any=false;
    for(int i=0;i<MAX_EVENTS;i++)if(*state.reminders[i].text)any=true;
    if(!any){toast(S_INFO,"Takvimde henüz etkinlik yok.");return;}
    char name[FS_NAME];
    if(!fs_spare_name(FS_DOCS,id<0?"Takvim.ics":"Etkinlik.ics",name)){
        toast(S_WARNING,"Belgeler klasöründe yeni ad bulunamadı.");return;
    }
    if(!send||!volume){picker_save(id,NODE_ICAL,FS_DOCS,name,save_as);return;}
    int file=-1;const char *msg=write_file(id,FS_DOCS,name,&file);
    if(msg)toast(S_WARNING,msg);
    else launch(APP_TRANSFER,file);
}

static void choices(Rect r,int field,int active,const char *const labels[8]){
    int step=r.w/4;
    for(int i=0;i<8;i++){
        Rect cell=box(r.x+(i%4)*step,r.y+i/4*34,step-4,30);
        bool chosen=active==i;
        int a=field==1?PERIOD:ALARM;
        rounded(cell,10,chosen?th.selected:is_hot(a,i)?th.hover:th.card,239);
        if(chosen)border(cell,10,th.accent,form.field==field?255:135);
        center(cx(cell),cy(cell),chosen?B13:M13,chosen?th.ink:th.subtle,labels[i]);
        hit(cell,a,i);
    }
}
static void editor(Rect body){
    int width=min(678,body.w-52),x=cx(body)-width/2,y=cy(body)-170;
    Date d=form.date;
    char title[80];FMT(title,"%d %s %d",d.day,months[d.month-1],d.year);
    bool series=form.id>=0&&RECURRENCE(prefs.event_rule[form.id]);
    text(x,y+13,B20,th.ink,form.id<0?"Etkinlik ekle":series?"Diziyi düzenle":"Etkinliği düzenle");
    endtext(x+width,y+13,B14,th.subtle,title);
    Rect r=box(x,y+42,width,42);
    card(r,12);
    if(!form.field)border(r,12,th.accent,233);
    symbol(S_CALENDAR,x+13,cy(r)-10,20,th.subtle);
    Rect old=clip;
    int size=twn(M15,form.text,form.at);
    int start=x+46-max(0,size-width+71);
    clip=intersect(old,box(x+44,r.y+2,width-56,r.h-4));
    if(!*form.text)text(start,cy(r),M15,th.faint,"Etkinlik adı veya saat ve ad yaz. Örnek 14:30 Vapur");
    else{
        if(!form.field&&form.all)rounded(box(start-1,r.y+9,tw(M15,form.text)+3,24),4,th.accent,65);
        text(start,cy(r),M15,th.ink,form.text);
    }
    if(!form.field&&!form.all)fill(box(start+size,r.y+11,2,20),th.accent,240);
    clip=old;hit(r,TEXT,0);
    int col=x+104;
    text(x,y+117,B14,th.ink,"Tekrar");
    choices(box(col,y+101,width-100,64),1,RECURRENCE(form.rule),periods);
    text(x,y+205,B14,th.ink,"Bildirim");
    if(agenda_time(form.text)>=0)choices(box(col,y+189,width-100,64),2,ALERT_TIME(form.rule),warnings);
    else{
        rounded(box(col,y+189,width-104,64),12,th.card,166);
        text(col+15,y+221,M13,th.subtle,"Bildirim almak için etkinliğin başına bir saat ekle.");
    }
    text(x,y+313,B14,th.ink,"Renk");
    if(*form.error)trunc_text(x,y+271,width,M13,th.bad,form.error);
    else if(series)text(x,y+271,M13,th.subtle,"Bu değişiklik ilk tarihten itibaren tüm tekrarları etkiler.");
    for(int i=0;i<4;i++){
        Rect b=box(col+34*i,y+297,31,31);
        Color c=calendar_dot(i);
        circle(cx(b),cy(b),10,c,255);
        if(i==EVENT_COLOR(form.rule)){
            border(inset(b,1),15,c,form.field==3?255:184);
            circle(cx(b),cy(b),3,WHITE,245);
        }
        hit(b,TINT,i);
    }
    btn(box(x+width-247,y+292,110,42),CANCEL,0,"Vazgeç",0,false,false);
    btn(box(x+width-126,y+292,126,42),ACCEPT,0,"Kaydet",S_CHECK,true,false);
}
static void preview(Rect body){
    AgendaImport *a=&form.imported;
    int width=min(694,body.w-54),x=cx(body)-width/2,y=body.y+20;
    text(x,y+16,B20,th.ink,"Takvime aktar");
    Node *src=node(form.id);
    if(src)endtext(x+width,y+16,M13,th.subtle,tw(M13,src->name)<width-230?src->name:"ICS");
    char detail[152];
    FMT(detail,"%d yeni     %d aynı     %d atlanan     %d sadeleştirilen",a->count,a->duplicates,a->skipped,a->simplified);
    text(x,y+52,M14,th.subtle,detail);
    Rect list=box(x,y+77,width,body.h-208);
    rounded(list,17,th.card,203);
    form.visible=max(1,(list.h-16)/46);
    form.top=clamp(form.top,0,max(0,a->count-form.visible));
    if(!a->count)center(cx(list),cy(list),B15,th.subtle,"Eklenecek yeni etkinlik bulunamadı.");
    for(int i=0;i<form.visible&&i+form.top<a->count;i++){
        int idx=i+form.top;
        Reminder *r=a->events+idx;
        int mid=list.y+31+i*46;
        char date[32];FMT(date,"%02d.%02d.%04d",r->day,r->month,r->year);
        circle(x+19,mid,4,calendar_dot(EVENT_COLOR(a->rules[idx])),255);
        text(x+37,mid,M13,th.subtle,date);
        trunc_text(x+146,mid,width-284,B14,th.ink,r->text);
        endtext(x+width-26,mid,M13,th.subtle,periods[RECURRENCE(a->rules[idx])]);
        if(i)fill(box(x+20,mid-24,width-40,1),th.line,115);
    }
    if(form.visible<a->count){
        int h=list.h-20;
        rounded(box(right(list)-8,list.y+10+h*form.top/a->count,4,max(9,h*form.visible/a->count)),2,th.faint,186);
    }
    int foot=bottom(body)-45;
    const char *info=*form.error?form.error:a->count>form.free?"Yeterli boş yer yok. Hiçbir etkinlik eklenmedi.":
        "Başlangıç, başlık ve desteklenen tekrarlar alınır. Kaynak dosya korunur.";
    trunc_text(x,foot-48,width,M13,*form.error||a->count>form.free?th.bad:th.subtle,info);
    FMT(detail,"%d boş yer",form.free);
    text(x,foot,M13,th.subtle,detail);
    if(a->count>form.visible){
        tool(box(x+118,foot-18,35,36),UP,0,S_UP,"Önceki sayfa",false);
        tool(box(x+158,foot-18,35,36),DOWN,0,S_DOWN,"Sonraki sayfa",false);
    }
    btn(box(x+width-254,foot-21,108,42),CANCEL,0,"Vazgeç",0,false,false);
    btn(box(x+width-135,foot-21,135,42),ACCEPT,0,a->count?"Ekle":"Kapat",S_CHECK,true,a->count>form.free);
}
void calendar_form(Rect r){
    window_paper(r,0);
    if(form.mode==CAL_EDIT)editor(r);else preview(r);
}
static void set_field(int which,int n){
    form.field=which;
    if(which==1)form.rule=(form.rule&~7)|(n&7);
    if(which==2&&agenda_time(form.text)>=0)form.rule=(form.rule&~56)|((n&7)<<3);
    if(which==3)form.rule=(form.rule&63)|((n&3)<<6);
}
static void step(int delta){
    int pos=form.field==1?RECURRENCE(form.rule):form.field==2?ALERT_TIME(form.rule):EVENT_COLOR(form.rule);
    set_field(form.field,pos+delta+8);
}
void calendar_input(Event e,Hit h){
    if(e.type==EV_SCROLL&&form.mode==CAL_PREVIEW){form.top+=e.scroll;dirty=true;return;}
    if(e.type!=EV_KEY&&(e.type!=EV_RELEASE||e.button!=1))return;
    dirty=true;*form.error=0;
    bool key=e.type==EV_KEY;
    int cmd=key?(e.key==KEY_ESC?CANCEL:e.key==KEY_ENTER?ACCEPT:0):h.action;
    if(cmd==CANCEL){calendar_idle();return;}
    if(form.mode==CAL_PREVIEW){
        if(cmd==ACCEPT)accept();
        else if(cmd==UP||(key&&e.key==KEY_PGUP))form.top-=form.visible;
        else if(cmd==DOWN||(key&&e.key==KEY_PGDN))form.top+=form.visible;
        else if(key&&e.key==KEY_UP)form.top--;
        else if(key&&e.key==KEY_DOWN)form.top++;
        return;
    }
    if(cmd==ACCEPT){commit();return;}
    if(!key){
        if(cmd==TEXT){form.field=0;form.all=false;form.at=strlen(form.text);}
        if(cmd==PERIOD||cmd==ALARM||cmd==TINT)set_field(cmd-PERIOD+1,h.index);
    }else if(e.key==KEY_TAB){
        int dir=e.mods&MOD_SHIFT?3:1;
        do{form.field=(form.field+dir)%4;}while(form.field==2&&agenda_time(form.text)<0);
    }else if(!form.field)edit_line(e,form.text,sizeof form.text,&form.at,&form.all);
    else if(e.key==KEY_LEFT)step(-1);
    else if(e.key==KEY_RIGHT||e.key==KEY_SPACE)step(1);
    else if(e.key==KEY_UP||e.key==KEY_DOWN)step(4);
    else if(e.key>=KEY_1&&e.key<=KEY_8)set_field(form.field,e.key-KEY_1);
}
