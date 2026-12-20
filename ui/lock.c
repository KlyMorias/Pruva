#include "apps.h"
#include "lock.h"
enum { UNLOCK=1,LAYOUT,POWER,FIELD,PROFILES };
static Secret secret;
static bool deriving,cold,warning;
static int progress,attempts;
static u64 blocked_until;

bool secret_input(Secret *s,Event e){
    if(e.type!=EV_KEY||e.mods&(MOD_META|MOD_ALT|MOD_CTRL))return false;
    int n=strlen(s->value);
    if(e.key==KEY_BACKSPACE&&n){
        int before=prev_char(s->value,n);
        secure_erase(s->value+before,n-before);
        s->length--;dirty=true;return true;
    }
    if(e.ch<32||e.ch==127||e.ch>0x10ffff)return false;
    char tmp[4];int k=utf8_write(tmp,e.ch);
    if(n+k>=PASS_CAP){secure_erase(tmp,sizeof tmp);return false;}
    memcpy(s->value+n,tmp,k);s->value[n+k]=0;
    secure_erase(tmp,sizeof tmp);
    s->length++;dirty=true;return true;
}
void secret_field(Rect r,int action,int index,const Secret *s,bool focused,bool glass){
    Color ink=glass?WHITE:th.ink;
    rounded(r,glass?24:14,glass?0x051325:th.card,glass?127:255);
    border(r,glass?24:14,glass?0xa9d4eb:focused?th.accent:th.line,glass?111:252);
    symbol(S_LOCK,r.x+14,cy(r)-9,18,glass?0xc7d7fa:th.faint);
    int start=r.x+45,maxdots=(r.w-69)/10;
    if(!s->length&&glass)text(start,cy(r),M15,0xc3cfeb,"Parola");
    int dots=min(s->length,maxdots);
    for(int i=0;i<dots;i++)circle(start+4+i*10,cy(r),3,ink,255);
    if(focused&&(!glass||dots))fill(box(start+10*dots+2,cy(r)-10,2,20),glass?0xb0eeff:th.accent,250);
    hit(r,action,index);
}
static void start_lock(void){
    cold=fs_locked;clipboard_lock();
    if(!cold){recorder_finish();video_pause();music_stop();fs_save();}
    set_popup(0);
    pressed=hover=(Hit){.owner=OWNER_NONE};
    secure_erase(&secret,sizeof secret);
    derive_cancel();deriving=warning=false;attempts=0;blocked_until=0;
    ui_mode=MODE_LOCKED;set_wallpaper(1);dirty=true;
    logf_("Session: %s locked, encrypted=%d\n",cold?"boot":"screen",fs_encrypted);
}
void lock_begin(void){
    if(!fs_locked&&(pointer_buttons||modal_open||capture_active()))return;
    start_lock();
}
void lock_automatic(void){
    if(capture_active())capture_input((Event){.type=EV_KEY,.key=KEY_ESC});
    start_lock();
}
static void welcome_back(void){
    secure_erase(&secret,sizeof secret);
    derive_cancel();deriving=warning=false;
    if(cold)enter_desktop();
    else {ui_mode=MODE_DESKTOP;apply_preferences();dirty=true;}
    logf_("Session: unlocked\n");
}
static void submit(void){
    if(blocked_until>now||deriving)return;
    if(!fs_encrypted){welcome_back();return;}
    if(!secret.length)return;
    if(derive_begin(secret.value,fs_salt)){
        deriving=true;progress=0;warning=false;
    }
    secure_erase(&secret,sizeof secret);
    dirty=true;
}
void lock_tick(void){
    if(blocked_until&&now>=blocked_until){blocked_until=0;dirty=true;}
    if(!deriving)return;
    if(!derive_step()){
        int p=derive_progress();
        if(p-progress>=4){progress=p;dirty=true;}
        return;
    }
    VaultKey k;
    bool ok=derive_finish(&k)&&fs_unlock(&k);
    secure_erase(&k,sizeof k);
    deriving=false;
    if(ok){welcome_back();return;}
    warning=true;attempts++;
    blocked_until=millis()+min(attempts,5)*1100;
    dirty=true;
    logf_("Session: authentication failed\n");
}
void lock_input(Event e,Hit h){
    if(deriving)return;
    int cmd=e.type==EV_RELEASE&&e.button==1&&h.owner==OWNER_MODAL?h.action:0;
    if(e.type==EV_KEY){
        if(e.key==KEY_CAPS)dirty=true;
        if(e.key==KEY_ENTER)cmd=UNLOCK;
        if(e.key==KEY_F3)cmd=LAYOUT;
        if(e.key==KEY_F6)cmd=PROFILES;
        if(e.key==KEY_ESC){secure_erase(&secret,sizeof secret);dirty=true;return;}
        if(e.key==KEY_F4&&(e.mods&MOD_ALT))cmd=POWER;
        if(fs_encrypted&&!blocked_until&&secret_input(&secret,e)){warning=false;return;}
    }
    if(cmd==PROFILES&&cold&&profile_return()){
        secure_erase(&secret,sizeof secret);profiles_open();return;
    }
    if(cmd==POWER){secure_erase(&secret,sizeof secret);ask_power();return;}
    if(cmd==LAYOUT){layout_us=!layout_us;dirty=true;}
    if(cmd==UNLOCK)submit();
}
static void glass_tool(Rect r,int action,int sym,const char *label){
    frosted(r,r.h/2,0x0a1623,is_hot(action,0)?179:125);
    if(*label)label_icon(r,sym,B14,WHITE,label);else symbol(sym,cx(r)-10,cy(r)-10,20,WHITE);
    hit(r,action,0);
}
void lock_draw(void){
    owner=OWNER_MODAL;
    fill(SCREEN,0x030a11,54);
    icon(I_PRUVA,29,26,29);text(68,40,B18,WHITE,"Pruva");
    if(cold&&profile_count()>1&&!deriving)
        glass_tool(box(sw-339,21,146,42),PROFILES,S_USER,"Profiller   F6");
    glass_tool(box(sw-180,21,86,42),LAYOUT,S_KEYBOARD,layout_us?"US":"TR");
    glass_tool(box(sw-80,21,46,42),POWER,S_POWER,"");
    int x=sw/2,y=sh/2-182;
    char time[28],date[75];
    FMT(time,"%02d:%02d",today.hour,today.minute);
    FMT(date,"%d %s %s",today.day,months[today.month-1],days[day_of_week(today.year,today.month,today.day)]);
    center(x,y+33,H72,WHITE,time);
    center(x,y+100,M18,WHITE,date);
    Rect card=box(x-213,y+163,426,206);
    shadow(card,29,30,80);
    frosted(card,29,0x102333,138);
    int cy0=card.y;
    if(cold){
        frosted(box(x-34,cy0-34,68,68),34,0x125981,191);
        icon(I_PRUVA,x-21,cy0-22,42);
    }else avatar(x,cy0,34,prefs.name);
    if(cold&&profile_count()>1){
        char label[48];
        FMT(label,"Profil %u   ·   Kilidi aç",active_profile+1);
        center(x,cy0+63,B20,WHITE,active_profile?label:"Ana profil   ·   Kilidi aç");
    }else if(cold)center(x,cy0+63,B20,WHITE,"Pruva’nın kilidini aç");
    else {
        int width=min(352,tw(B20,prefs.name));
        trunc_text(x-width/2,cy0+63,352,B20,WHITE,prefs.name);
    }
    if(deriving){
        center(x,cy0+114,M15,0xe1eaff,"Parola doğrulanıyor…");
        Rect bar=box(x-136,cy0+145,272,6);
        rounded(bar,3,WHITE,43);
        bar.w=max(4,bar.w*progress/100);
        rounded(bar,3,0x81e6ff,255);
    }else if(fs_encrypted){
        secret_field(box(x-178,cy0+91,298,48),FIELD,0,&secret,true,true);
        Rect next=box(x+130,cy0+91,48,48);
        frosted(next,24,blocked_until?0x485869:is_hot(UNLOCK,0)?0x1d8eb7:0x0c719e,224);
        symbol(S_RIGHT,next.x+12,next.y+12,24,WHITE);hit(next,UNLOCK,0);
        const char *hint=warning?"Parola yanlış veya kayıtlar okunamadı.":input_caps()?"Büyük harf kilidi açık":"Enter   Kilidi aç       F3   Klavye";
        center(x,cy0+170,M13,warning?0xffc1b8:0xd9e7ef,hint);
    }else{
        glass_tool(box(x-104,cy0+89,208,48),UNLOCK,S_RIGHT,"Devam et");
        center(x,cy0+168,M13,0xd9e7ef,"Bu profil parola gerektirmiyor.");
    }
}
