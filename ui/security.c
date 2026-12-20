/* Local session security. The desktop stays suspended while a new key is
 * derived or data is being copied. This prevents stale open files from
 * replacing the set of files under rotation. */
#include "apps.h"
#include "exchange.h"
#include "password.h"
#include "lock.h"

enum Stage { OPTIONS,CHANGE,CHECK,DERIVE,COPYING,RESULT };
enum { BACK=1,NEXT,IDLE,FIELD,LOCK };
static enum Stage stage;
static Secret pass[3];
static VaultKey previous;
static int focus,percent;
static u64 last_redraw;
static const char *error;

static const char *const intervals[]={"Kapalı","1 dk","5 dk","15 dk","30 dk"};
u64 idle_duration(void){
    static const u8 minutes[]={0,1,5,15,30};
    return (u64)minutes[clamp(prefs.auto_lock,0,COUNT(minutes)-1)]*60000;
}
static void erase(void){
    secure_erase(pass,sizeof pass);secure_erase(&previous,sizeof previous);
    derive_cancel();focus=percent=0;error=NULL;
}
static bool busy(void){
    return stage==CHECK||stage==DERIVE||stage==COPYING;
}
bool security_idle(void){
    if(busy()||password.phase==PW_RESTART)return false;
    erase();password_cancel();return true;
}
void security_open(void){
    if(ui_mode!=MODE_DESKTOP||!volume||!fs_encrypted||fs_locked)return;
    if(exchange_busy()){toast(S_INFO,"Açık aktarımın bitmesini bekle.");return;}
    if(!save_changes()||fs_failed){toast(S_WARNING,"Önce açık dosyalarını kaydet.");return;}
    video_pause();music_stop();
    erase();password_cancel();stage=OPTIONS;
    ui_mode=MODE_SECURITY;dirty=true;
    logf_("Security: idle_ms=%lu\n",idle_duration());
}
static void delay_choice(int i){
    if(i<0||i>=COUNT(intervals))return;
    error=NULL;
    if(prefs.auto_lock!=i){
        prefs.auto_lock=i;fs_change();
        if(!fs_save())error="Kilit süresi diske kaydedilemedi.";
    }
    logf_("Security: delay=%lu\n",idle_duration());
}
static void previous_page(void){
    if(!password_cancel())return;
    erase();
    if(stage==OPTIONS){ui_mode=MODE_DESKTOP;return;}
    stage=OPTIONS;
}
static void confirm(void){
    if(!pass[0].length){focus=0;error="Mevcut parolanı gir.";return;}
    if(pass[1].length<PASS_MIN){focus=1;error="Yeni parola en az 12 karakter olmalı.";return;}
    if(!secure_equal(pass[1].value,pass[2].value,PASS_CAP)){
        focus=2;secure_erase(pass+2,sizeof *pass);error="Yeni parolalar eşleşmiyor.";return;
    }
    if(secure_equal(pass[1].value,pass[0].value,PASS_CAP)){
        secure_erase(pass+1,2*sizeof *pass);focus=1;
        error="Yeni parola mevcut paroladan farklı olmalı.";return;
    }
    if(!derive_begin(pass[0].value,fs_salt)){erase();error="Mevcut parola doğrulanamadı.";return;}
    secure_erase(pass,sizeof *pass);secure_erase(pass+2,sizeof *pass);
    stage=CHECK;percent=0;last_redraw=now;error=NULL;
    logf_("Security: verifying current session\n");
}
static void derive(void){
    if(!derive_step()){percent=derive_progress();return;}
    if(stage==CHECK){
        if(!derive_finish(&previous)||!fs_unlock(&previous)){
            erase();stage=CHANGE;error="Mevcut parola yanlış.";
            logf_("Security: password change denied\n");
            return;
        }
        bool ok=derive_begin(pass[1].value,NULL);
        secure_erase(pass+1,sizeof *pass);
        if(!ok){erase();stage=CHANGE;error="Güvenli rastgele sayı kaynağı gerekli.";return;}
        stage=DERIVE;percent=0;
    }else{
        VaultKey fresh;
        bool ok=derive_finish(&fresh)&&password_begin(&previous,&fresh,true);
        secure_erase(&fresh,sizeof fresh);erase();
        if(!ok){stage=CHANGE;error="Parola değişikliği başlatılamadı. Diski kontrol et.";return;}
        stage=COPYING;
    }
}
void security_tick(void){
    if(!busy())return;
    enum Stage old=stage;
    if(stage==COPYING){
        password_step();
        percent=password.percent;
        if(password.phase!=PW_COMMIT&&password.phase!=PW_COPY)stage=RESULT;
    }else derive();
    if(stage!=old||now-last_redraw>=84){dirty=true;last_redraw=now;}
}
void security_input(Event e,Hit h){
    int action=0,index=0;
    if(e.type==EV_RELEASE&&h.owner==OWNER_SETUP&&e.button==1){action=h.action;index=h.index;}
    if(e.type==EV_KEY){
        if(e.key==KEY_ESC)action=BACK;
        else if(e.key==KEY_ENTER)action=NEXT;
        else if(stage==CHANGE){
            if(e.key==KEY_TAB){focus=(focus+(e.mods&MOD_SHIFT?2:1))%3;dirty=true;}
            else if(secret_input(pass+focus,e))error=NULL;
            return;
        }else if(stage==OPTIONS){
            if(e.key==KEY_L)action=LOCK;
            if(e.key==KEY_LEFT||e.key==KEY_RIGHT){
                action=IDLE;index=(prefs.auto_lock+(e.key==KEY_LEFT?4:1))%5;
            }
            if(e.key>=KEY_1&&e.key<=KEY_5){action=IDLE;index=e.key-KEY_1;}
        }
    }
    if(!action)return;
    dirty=true;
    if(action==BACK){previous_page();return;}
    if(stage==OPTIONS){
        if(action==NEXT){erase();stage=CHANGE;}
        if(action==IDLE)delay_choice(index);
        if(action==LOCK){previous_page();lock_begin();}
    }else if(stage==CHANGE){
        if(action==FIELD)focus=clamp(index,0,2);
        if(action==NEXT){
            if(e.type==EV_KEY&&focus<2)focus++;
            else confirm();
        }
    }else if(stage==RESULT&&action==NEXT){
        if(password.phase==PW_RESTART)reboot();
        previous_page();
    }
}
static void options(Rect b,int by){
    int x=b.x,y=b.y,w=b.w;
    Rect user=box(x,y,w,80);
    card(user,17);
    avatar(x+40,cy(user),22,prefs.name);
    trunc_text(x+79,y+28,w-271,B16,th.ink,prefs.name);
    text(x+79,y+53,M14,th.good,"Disk şifrelemesi açık");
    btn(box(right(b)-181,y+20,165,40),LOCK,0,"Şimdi kilitle   L",S_LOCK,false,false);
    text(x+2,y+124,B16,th.ink,"Otomatik kilit");
    endtext(right(b)-4,y+124,M14,th.subtle,"←   →");
    Rect row=box(x,y+150,w,43);
    rounded(row,21,th.field,255);
    for(int i=0;i<5;i++){
        int start=x+3+i*(w-6)/5,end=x+3+(i+1)*(w-6)/5;
        chip(box(start,row.y+3,end-start,37),IDLE,i,intervals[i],i==prefs.auto_lock);
    }
    paragraph(x+3,y+220,w-10,R15,th.subtle,23,
       "Klavye ve fare kullanılmadığında ekranı kilitle. Açık uygulamalar bellekte kalır. Oturuma dönmek için parola gerekir.");
    if(error)text(x+2,y+294,M14,th.bad,error);
    else text(x+2,y+294,M14,th.subtle,"Yedek dosyalarının parolası ayrıca yönetilir.");
    btn(box(right(b)-214,by,214,42),NEXT,0,"Parolayı değiştir",S_RIGHT,true,false);
}
static void form(Rect r,int by){
    int x=r.x,y=r.y,w=r.w;
    static const char *const fields[]={"Mevcut parola","Yeni parola","Yeni parolayı tekrarla"};
    for(int i=0;i<3;i++){
        int top=y+i*89;
        text(x+3,top+7,B14,th.ink,fields[i]);
        if(!i)endtext(right(r)-3,top+7,M13,th.subtle,input_caps()?"Büyük harf kilidi açık":layout_us?"EN  ·  US":"TR  ·  Q");
        if(i==1)endtext(right(r)-3,top+7,M13,th.subtle,"En az 12 karakter");
        secret_field(box(x,top+26,w,44),FIELD,i,pass+i,focus==i,false);
    }
    char size[32],detail[190];
    fs_size(size,sizeof size,fs_store_used());
    if(fs_store_used())FMT(detail,"Dosyalar yeniden şifrelenecek. Bunun için en az %s geçici boş alan gerekli.",size);
    else COPY(detail,"Bu profilin verileri yeni parolayla tekrar şifrelenecek.");
    paragraph(x+2,y+271,w-7,R14,error?th.bad:th.subtle,21,error?error:detail);
    btn(box(right(r)-202,by,202,42),NEXT,0,"Parolayı değiştir",S_LOCK,true,false);
}
void security_draw(void){
    owner=OWNER_SETUP;
    Rect p=box(sw/2-335,sh/2-264,670,528);
    panel(p,28,true);
    int x=p.x+38,y=p.y+33,w=p.w-76,edge=x+w,by=bottom(p)-75;
    app_icon(I_SETTINGS,x-2,y-3,52);
    text(x+65,y+12,B24,th.ink,stage==OPTIONS?"Oturum güvenliği":"Parola değişikliği");
    text(x+65,y+42,M13,th.subtle,"Yerel profil   ·   PruvaFS");
    Rect b=box(x,y+84,w,320);
    if(password.phase!=PW_COMMIT&&password.phase!=PW_RESTART&&stage!=RESULT)
        btn(box(x,by,130,42),BACK,0,busy()?"Vazgeç":"Geri",S_LEFT,false,false);
    if(stage==OPTIONS)options(b,by);
    if(stage==CHANGE)form(b,by);
    if(busy()){
        int top=b.y;
        symbol(S_LOCK,cx(p)-23,top+27,46,th.accent);
        const char *label=stage==CHECK?"Mevcut parola doğrulanıyor":stage==DERIVE?"Yeni anahtar hazırlanıyor":
            password.phase==PW_COMMIT?"Profil kaydediliyor":"Dosyalar yeniden şifreleniyor";
        center(cx(p),top+121,B18,th.ink,label);
        rounded(box(x+52,top+161,w-104,8),4,th.line,255);
        rounded(box(x+52,top+161,max(8,(w-104)*percent/100),8),4,th.accent,255);
        char status[24];FMT(status,"%%%d",percent);
        center(cx(p),top+208,B16,th.ink,status);
        center(cx(p),top+267,M14,th.subtle,"Tamamlanana kadar bilgisayarı kapatma.");
    }else if(stage==RESULT){
        bool ok=password.phase==PW_DONE,uncertain=password.phase==PW_RESTART;
        symbol(ok?S_CHECK:S_WARNING,cx(p)-23,b.y+31,46,ok?th.good:th.bad);
        center(cx(p),b.y+121,B21,th.ink,ok?"Parolan değiştirildi":
            password.phase==PW_MIRROR?"Yeni parola etkin":uncertain?"Disk denetimi gerekli":"Parolan değişmedi");
        paragraph(x+51,b.y+166,w-102,R15,th.subtle,23,ok?
            "Bu oturumu açmak için artık yeni parolanı kullan. Önceden aldığın yedeklerin parolası değişmedi.":password.error);
        btn(box(edge-205,by,205,42),NEXT,0,uncertain?"Yeniden başlat":"Tamam",uncertain?S_RESTART:S_CHECK,true,false);
    }
}
