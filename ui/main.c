#include "apps.h"
#include "dock.h"
#include "lock.h"
#include "service.h"
#include "care.h"
int ui_mode;
u64 frame_count;
static bool power_dialog,save_error;
static u64 last_date,last_input;
void apply_preferences(void){
    int old_w=sw,old_h=sh;
    if(gfx_resize(prefs.screen_scale)){
        resize_windows(old_w,old_h);
        pressed=hover=(Hit){.owner=OWNER_NONE};
        dock_cancel();
    }
    cursor_size=prefs.cursor_size==2?54:prefs.cursor_size==1?39:27;
    glass_finish=clamp(prefs.glass,0,GLASS_SOLID);
    theme_set(prefs.dark,prefs.accent);picture_wall();
    pointer_speed=prefs.speed;layout_us=prefs.us;screen_light=prefs.light;
    today=get_date(prefs.timezone);dirty=true;
}
void display_change(int scale){
    if(pointer_buttons)return;
    prefs.screen_scale=clamp(scale,minimum_scale(),maximum_scale());
    apply_preferences();fs_change();
    logf_("Display: scale=%d logical=%dx%d hardware=%ux%u\n",screen_scale,sw,sh,boot->width,boot->height);
}
void enter_desktop(void){
    ui_mode=MODE_DESKTOP;last_input=now;apply_preferences();desktop_begin();dirty=true;
    logf_("Display: scale=%d cursor=%d contrast=%u\n",screen_scale,cursor_size,prefs.contrast);
    logf_("Desktop style: dark=%u icons=%u glass=%u\n",prefs.dark,prefs.icon_style,prefs.glass);
    logf_("DESKTOP %s\n",volume?"installed":"live");
}
void ui_init(void){
    now=millis();last_date=now;
    apply_preferences();ui_mode=MODE_WELCOME;
    if(profile_picker)profiles_open();else if(fs_locked)lock_begin();else if(payload->installed)enter_desktop();
}
void ask_power(void){power_dialog=true;dirty=true;}
void request_power(bool restart){
    if(!save_changes()&&!save_error){power_dialog=true;save_error=true;dirty=true;return;}
    fill(SCREEN,0x0a1533,255);icon(I_PRUVA,sw/2-37,sh/2-68,74);
    center(sw/2,sh/2+38,M17,WHITE,restart?"Pruva yeniden başlatılıyor":"Bilgisayar kapatılıyor");
    present(SCREEN);
    if(restart)reboot();else poweroff();
}
static void power_view(void){
    owner=OWNER_MODAL;fill(SCREEN,0x020d28,106);hit(SCREEN,ACTION_BODY,0);
    Rect r=box(sw/2-225,sh/2-124,450,248);panel(r,24,true);
    symbol(S_POWER,cx(r)-19,r.y+28,38,th.accent);
    center(cx(r),r.y+104,B22,th.ink,"Oturumu sonlandır");
    center(cx(r),r.y+143,M14,save_error?th.bad:th.subtle,save_error?"Kayıt başarısız. Değişiklikler kaybolabilir.":volume?"Dosyaların diske kaydedilecek.":"Deneme oturumundaki değişiklikler kaybolur.");
    btn(box(r.x+22,r.y+183,105,42),1,0,"Vazgeç",0,false,false);
    btn(box(r.x+137,r.y+183,166,42),2,0,"Yeniden başlat",S_RESTART,false,false);
    btn(box(r.x+313,r.y+183,114,42),3,0,"Kapat",S_POWER,true,false);
}
static void power_input(Event e,Hit h){
    int a=0;
    if(e.type==EV_RELEASE&&e.button==1)a=h.action;
    if(e.type==EV_KEY){
        if(e.key==KEY_ESC)a=1;
        if(e.key==KEY_R)a=2;
        if(e.key==KEY_ENTER)a=3;
    }
    if(a==1){save_error=false;power_dialog=false;dirty=true;}
    if(a==2||a==3)request_power(a==2);
}
void ui_event(Event e){
    last_input=now;
    if(ui_mode==MODE_DESKTOP&&capture_active()){capture_input(e);return;}
    Hit target=find_hit(e.x,e.y);
    if(e.type==EV_MOVE){
        if(target.owner!=hover.owner||target.action!=hover.action||target.index!=hover.index)dirty=true;
        hover=target;if(ui_mode==MODE_DESKTOP&&!power_dialog)desktop_input(e,target);return;
    }
    if(e.type==EV_PRESS){pressed=target;dirty=true;}
    if(e.type==EV_RELEASE){
        if(ui_mode==MODE_DESKTOP&&!power_dialog&&(dock_release(e)||paint_release(e)||files_release(e)||windows_release(e))){pressed=(Hit){.owner=OWNER_NONE};return;}
        bool same=pressed.owner==target.owner&&pressed.action==target.action&&pressed.index==target.index;
        pressed=(Hit){.owner=OWNER_NONE};dirty=true;if(!same)return;
    }
    if(power_dialog){power_input(e,target);return;}
    if(ui_mode==MODE_CARE)care_input(e,target);
    else if(ui_mode==MODE_SECURITY)security_input(e,target);
    else if(ui_mode==MODE_PROFILES)profiles_input(e,target);
    else if(ui_mode==MODE_BACKUP)backup_input(e,target);
    else if(ui_mode==MODE_SERVICE)maintain_input(e,target);
    else if(ui_mode==MODE_LOCKED)lock_input(e,target);
    else if(ui_mode==MODE_WELCOME)welcome_input(e,target);
    else if(ui_mode==MODE_SETUP)setup_input(e,target);
    else desktop_input(e,target);
}
static void check_idle(void){
    if(ui_mode==MODE_LOCKED||!volume||!fs_encrypted||!idle_duration()){
        last_input=now;return;
    }
    if(now-last_input<idle_duration()||pointer_buttons)return;
    if(ui_mode==MODE_CARE)care_cancel();
    if(ui_mode==MODE_PROFILES&&!profiles_idle())return;
    if(ui_mode==MODE_SECURITY&&!security_idle())return;
    if(ui_mode==MODE_BACKUP&&!backup_idle())return;
    if(ui_mode==MODE_SERVICE&&!service_close())return;
    power_dialog=false;save_error=false;
    logf_("Session: auto-lock idle_ms=%lu\n",now-last_input);
    last_input=now;lock_automatic();
}
void ui_tick(void){
    now=millis();
    if(now-last_date>=1000){
        Date d=get_date(prefs.timezone);
        if(ui_mode==MODE_LOCKED&&d.minute!=today.minute)dirty=true;
        if(ui_mode==MODE_DESKTOP&&(d.minute!=today.minute||prefs.seconds||foreground()==APP_SETTINGS))dirty=true;
        last_date=now;today=d;
    }
    if(ui_mode==MODE_DESKTOP||(ui_mode==MODE_SERVICE&&volume)||(ui_mode==MODE_LOCKED&&!fs_locked))time_service();
    if(ui_mode==MODE_LOCKED&&!power_dialog)lock_tick();
    if(ui_mode==MODE_SETUP){web_tick();setup_tick();}
    if(ui_mode==MODE_SERVICE){web_tick();maintain_tick();}
    if(ui_mode==MODE_BACKUP)backup_tick();
    if(ui_mode==MODE_PROFILES)profiles_tick();
    if(ui_mode==MODE_SECURITY)security_tick();
    if(ui_mode==MODE_CARE)care_view_tick();
    check_idle();
    if(ui_mode==MODE_DESKTOP)desktop_tick();
    else if(recorder_active())recorder_finish();
}
bool ui_cursor_visible(void){
    return ui_mode!=MODE_DESKTOP||power_dialog||capture_active()||video_cursor();
}
bool ui_partial(void){
    return ui_mode==MODE_DESKTOP&&!power_dialog&&animation_present();
}
void ui_frame(void){
    animation_begin();
    frame_count++;dirty=false;ui_begin();
    if(ui_mode!=MODE_DESKTOP||!video_cinema())background();
    if(ui_mode==MODE_CARE)care_draw();
    else if(ui_mode==MODE_SECURITY)security_draw();
    else if(ui_mode==MODE_PROFILES)profiles_draw();
    else if(ui_mode==MODE_BACKUP)backup_draw();
    else if(ui_mode==MODE_SERVICE)maintain_draw();
    else if(ui_mode==MODE_LOCKED)lock_draw();
    else if(ui_mode==MODE_WELCOME)welcome_draw();
    else if(ui_mode==MODE_SETUP)setup_draw();
    else desktop_draw();
    if(power_dialog)power_view();
    ui_end();animation_end();
}
