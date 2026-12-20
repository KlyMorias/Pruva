/* The login chooser reads only the fixed slot number, the encryption
 * marker, and boot-time keyboard setting. Names and files stay sealed.
 * Switching away from an active desktop uses a clean restart so another
 * profile never receives windows, clipboard data or running tasks. */
#include "apps.h"
#include "exchange.h"
#include "lock.h"

enum Panel { CHOOSER,DASH,CREATE,DERIVING,RESULT,SIGN_OUT };
enum { PICK=1,ENTRY,POWER,NEXT,BACK,RESTART,RESCAN };
static enum Panel stage;
static enum ProfileStatus status[PROFILE_MAX];
static int selected,count,field,progress;
static bool success;
static const char *warning;
static Secret passwords[2];
static char name[48];

static void erase_fields(void){
    secure_erase(passwords,sizeof passwords);secure_erase(name,sizeof name);
    field=progress=0;warning=NULL;derive_cancel();
}
static bool occupied(int i){
    return status[i]==PROFILE_OPEN||status[i]==PROFILE_LOCKED;
}
static bool allowed(int i){
    if(i<0||i>=count)return false;
    if(stage==CHOOSER)return occupied(i);
    return !active_profile&&i>0&&status[i]==PROFILE_FREE;
}
static void refresh(void){
    count=profile_count();selected=-1;
    for(int i=0;i<count;i++){
        status[i]=profile_status(i);
        if(selected<0&&allowed(i))selected=i;
    }
    dirty=true;
}
void profiles_open(void){
    if(profile_count()<2)return;
    if(profile_picker){
        stage=CHOOSER;set_wallpaper(1);
    }else{
        if(ui_mode!=MODE_DESKTOP||!volume||fs_locked)return;
        if(exchange_busy()){toast(S_INFO,"Önce dosya aktarımının bitmesini bekle.");return;}
        if(!save_changes()){toast(S_WARNING,"Profiller için önce belgelerini kaydet.");return;}
        video_pause();music_stop();stage=DASH;
    }
    erase_fields();pressed=hover=(Hit){.owner=OWNER_NONE};
    ui_mode=MODE_PROFILES;refresh();
    logf_("Profiles: %s slots=%d\n",stage==CHOOSER?"chooser":"settings",count);
}
bool profiles_idle(void){
    if(stage==DERIVING||stage==CHOOSER)return false;
    erase_fields();return true;
}
static void go_back(void){
    erase_fields();
    if(stage==CHOOSER){ask_power();return;}
    if(stage==DASH){ui_mode=MODE_DESKTOP;return;}
    stage=DASH;refresh();
}
static void select_slot(int i){
    if(!allowed(i))return;
    selected=i;
    if(stage==CHOOSER){
        if(!profile_select(i)){refresh();warning="Profil açılamadı. Disk bağlantısını kontrol et.";return;}
        if(fs_locked)lock_begin();else enter_desktop();
        return;
    }
    erase_fields();stage=CREATE;
    logf_("Profiles: preparing=%d\n",selected+1);
}
static void next_slot(int dir){
    for(int i=1;i<=count;i++){
        int candidate=(selected+i*dir+count)%count;
        if(allowed(candidate)){selected=candidate;return;}
    }
}
static void confirm(void){
    if(!valid_name(name)){warning="Geçerli bir profil adı gir.";field=0;return;}
    if(passwords[0].length<PASS_MIN){warning="Parola en az 12 karakter olmalı.";field=1;return;}
    if(!secure_equal(passwords[0].value,passwords[1].value,PASS_CAP)){
        secure_erase(passwords+1,sizeof *passwords);
        warning="Parolalar eşleşmiyor.";field=2;return;
    }
    bool ok=derive_begin(passwords[0].value,NULL);
    secure_erase(passwords,sizeof passwords);
    if(!ok){warning="Güvenli rastgele sayı kaynağı bulunamadı.";field=1;return;}
    stage=DERIVING;warning=NULL;progress=0;
}
void profiles_tick(void){
    if(stage!=DERIVING)return;
    if(!derive_step()){
        int pct=derive_progress();
        if(pct-progress>=3){progress=pct;dirty=true;}
        return;
    }
    VaultKey key;
    success=derive_finish(&key)&&profile_create(selected,name,&key,true);
    secure_erase(&key,sizeof key);erase_fields();
    stage=RESULT;dirty=true;
}
static void edit_name(Event e){
    int n=strlen(name);
    if(e.key==KEY_BACKSPACE&&n){
        int pos=prev_char(name,n);secure_erase(name+pos,n-pos);
    }else if(e.ch>=32&&e.ch!=127&&e.ch!='/'&&e.ch!='\\'&&!(e.mods&(MOD_ALT|MOD_CTRL|MOD_META))){
        char ch[6]={0};utf8_write(ch,e.ch);
        if(n+strlen(ch)<sizeof name&&tw(M16,name)+tw(M16,ch)<=507)CAT(name,ch);
    }
    warning=NULL;dirty=true;
}
void profiles_input(Event e,Hit h){
    int action=0,index=0;
    if(e.type==EV_RELEASE&&h.owner==OWNER_SETUP&&e.button==1){action=h.action;index=h.index;}
    if(e.type==EV_KEY){
        if(e.key==KEY_ESC)action=BACK;
        else if(e.key==KEY_ENTER||e.key==KEY_KP_ENTER)action=NEXT;
        else if(stage==CREATE){
            if(e.key==KEY_TAB){field=(field+(e.mods&MOD_SHIFT?2:1))%3;dirty=true;}
            else if(!field)edit_name(e);
            else if(secret_input(passwords+field-1,e))warning=NULL;
            return;
        }else if(stage==CHOOSER||stage==DASH){
            if(e.key>=KEY_1&&e.key<=KEY_4){action=PICK;index=e.key-KEY_1;}
            if(e.key==KEY_LEFT||e.key==KEY_UP)next_slot(-1);
            if(e.key==KEY_RIGHT||e.key==KEY_DOWN||e.key==KEY_TAB)next_slot(1);
            if(e.key==KEY_F5)action=RESCAN;
            if(stage==DASH&&e.key==KEY_R)action=RESTART;
            if(stage==CHOOSER&&e.key==KEY_F4&&(e.mods&MOD_ALT))action=POWER;
            dirty=true;
        }
    }
    if(!action)return;
    dirty=true;
    if(action==BACK){go_back();return;}
    if(stage==DASH||stage==CHOOSER){
        if(action==PICK)select_slot(index);
        else if(action==NEXT)select_slot(selected);
        else if(action==POWER&&stage==CHOOSER)ask_power();
        else if(action==RESCAN){refresh();warning=NULL;}
        else if(action==RESTART&&stage==DASH)stage=SIGN_OUT;
    }else if(stage==CREATE){
        if(action==ENTRY)field=clamp(index,0,2);
        if(action==NEXT){
            if(e.type==EV_KEY&&field<2)field++;
            else confirm();
        }
    }else if(stage==RESULT){
        if(action==NEXT)go_back();
        if(action==RESTART&&success)stage=SIGN_OUT;
    }else if(stage==SIGN_OUT&&action==NEXT)request_power(true);
}
static const char *slot_name(int i){
    static const char *names[PROFILE_MAX]={"Ana profil","Profil 2","Profil 3","Profil 4"};
    return names[i];
}
static void portrait(int i,int x,int y,int r){
    static const Color top[]={0x5dcde2,0xbdaefa,0x72dfbd,0xefb476};
    static const Color foot[]={0x135593,0x4e50bd,0x116b69,0xb04d50};
    Rect circlebox=box(x-r,y-r,2*r,2*r);
    gradient(circlebox,r,top[i],foot[i]);
    border(circlebox,r,WHITE,90);
    char initial[3];FMT(initial,"%d",i+1);
    center(x,y,r>24?H32:H22,WHITE,initial);
}
static void chooser(void){
    fill(SCREEN,0x05101f,58);
    icon(I_PRUVA,27,26,32);text(69,42,B18,WHITE,"Pruva");
    Rect off=box(sw-78,22,44,44);
    frosted(off,22,0x0a192b,128);symbol(S_POWER,off.x+12,off.y+12,20,WHITE);hit(off,POWER,0);
    int total=0;
    for(int i=0;i<count;i++)if(status[i]!=PROFILE_FREE)total++;
    int x=(sw-(total*172-14))/2,y=sh/2-87;
    center(sw/2,y-81,H32,WHITE,"Oturum aç");
    center(sw/2,y-39,M15,0xdfeffc,"Devam etmek için profilini seç.");
    for(int i=0;i<count;i++)if(status[i]!=PROFILE_FREE){
        bool focus=selected==i||is_hot(PICK,i);
        Rect item=box(x,y,158,180);
        shadow(item,26,30,62);
        frosted(item,26,focus?0x1e4966:0x051a2f,focus?153:134);
        border(item,26,WHITE,focus?239:79);
        portrait(i,cx(item),y+58,34);
        center(cx(item),y+120,B17,WHITE,slot_name(i));
        center(cx(item),y+149,M13,0xdaebf9,status[i]==PROFILE_LOCKED?"Şifreli":status[i]==PROFILE_OPEN?"Parolasız":"Okunamadı");
        if(occupied(i))hit(item,PICK,i);
        x+=172;
    }
    center(sw/2,y+239,M14,warning?0xffcdc4:0xe5f3ff,warning?warning:"←   →    Seç       Enter    Devam et       F5    Yenile");
}
static void manage(Rect body,int by){
    int x=body.x,y=body.y,w=body.w,edge=x+w;
    for(int i=0;i<count;i++){
        Rect row=box(x,y+i*64,w,57);
        bool current=(unsigned)i==active_profile;
        bool add=allowed(i);
        rounded(row,15,add&&is_hot(PICK,i)?th.hover:th.card,231);
        border(row,15,selected==i?th.accent:th.line,219);
        if(status[i]==PROFILE_FREE){
            circle(x+33,cy(row),19,th.field,255);
            symbol(add?S_PLUS:S_USER,x+23,cy(row)-10,20,th.subtle);
        }else portrait(i,x+33,cy(row),20);
        char title[88];
        if(current)FMT(title,"%s   ·   %s",slot_name(i),prefs.name);
        else COPY(title,slot_name(i));
        text(x+69,cy(row)-10,B15,th.ink,title);
        const char *label=status[i]==PROFILE_LOCKED?"Şifreli":status[i]==PROFILE_OPEN?"Parolasız":
            status[i]==PROFILE_DAMAGED?"Bu profil okunamadı":"Boş profil alanı";
        text(x+69,cy(row)+11,M13,th.subtle,label);
        if(add){
            endtext(edge-44,cy(row),B14,th.accent,"Oluştur");
            symbol(S_PLUS,edge-33,cy(row)-9,18,th.accent);
            hit(row,PICK,i);
        }else if(current)endtext(edge-18,cy(row),B14,th.good,"Açık oturum");
    }
    paragraph(x+4,y+count*64+18,w-9,R14,th.subtle,21,active_profile?
       "Yeni profilleri ana profil oluşturabilir. Kullanıcı değiştirmek için bilgisayarı yeniden başlat. PRUVAPAY bölümü ortaktır.":
       "Yeni profiller parola gerektirir. Her profilin dosyaları ve ayarları ayrıdır. PRUVAPAY bölümü tüm profillerle paylaşılır.");
    btn(box(edge-200,by,200,42),RESTART,0,"Profil değiştir   R",S_RESTART,true,false);
}
static void form(Rect r,int by){
    int x=r.x,y=r.y,w=r.w;
    text(x+2,y+8,B14,th.ink,"Görünen ad");
    endtext(right(r)-2,y+8,M13,th.subtle,"Yalnızca oturum açıldıktan sonra görünür");
    Rect input=box(x,y+28,w,46);
    rounded(input,14,th.card,255);border(input,14,field?th.line:th.accent,255);
    symbol(S_USER,x+14,cy(input)-9,18,th.faint);
    text(x+45,cy(input),M16,th.ink,name);
    if(!field)fill(box(x+47+tw(M16,name),cy(input)-11,2,22),th.accent,255);
    hit(input,ENTRY,0);
    text(x+2,y+106,B14,th.ink,"Yeni parola");
    endtext(right(r)-2,y+106,M13,th.subtle,input_caps()?"Büyük harf kilidi açık":layout_us?"EN  ·  US":"TR  ·  Q");
    secret_field(box(x,y+126,w,46),ENTRY,1,passwords,field==1,false);
    text(x+2,y+204,B14,th.ink,"Parolayı tekrarla");
    secret_field(box(x,y+224,w,46),ENTRY,2,passwords+1,field==2,false);
    paragraph(x+2,y+297,w-5,R14,warning?th.bad:th.subtle,21,warning?warning:
       "En az 12 karakter kullan. Bu parola olmadan yeni profildeki dosyalar açılamaz.");
    btn(box(right(r)-175,by,175,42),NEXT,0,"Profil oluştur",S_LOCK,true,false);
}
void profiles_draw(void){
    owner=OWNER_SETUP;
    if(stage==CHOOSER){chooser();return;}
    Rect p=box(sw/2-344,sh/2-269,688,538);
    panel(p,29,true);
    int x=p.x+38,y=p.y+34,w=p.w-76,edge=x+w,by=bottom(p)-74;
    app_icon(I_SETTINGS,x-2,y-3,52);
    text(x+65,y+12,B24,th.ink,stage==DASH?"Yerel profiller":stage==SIGN_OUT?"Profil değiştir":"Yeni profil");
    char label[96];
    if(stage==DASH||stage==SIGN_OUT)FMT(label,"Bu bilgisayar    ·    %d profil alanı",count);
    else FMT(label,"%s    ·    Şifreli depolama",slot_name(selected));
    text(x+65,y+42,M13,th.subtle,label);
    Rect body=box(x,y+84,w,330);
    btn(box(x,by,124,42),BACK,0,stage==DERIVING||stage==SIGN_OUT?"Vazgeç":"Geri",S_LEFT,false,false);
    if(stage==DASH)manage(body,by);
    if(stage==CREATE)form(body,by);
    if(stage==DERIVING){
        portrait(selected,cx(body),body.y+62,34);
        center(cx(body),body.y+150,B18,th.ink,"Şifreli alan hazırlanıyor");
        rounded(box(x+56,body.y+201,w-112,8),4,th.line,255);
        rounded(box(x+56,body.y+201,max(8,(w-112)*progress/100),8),4,th.accent,255);
        center(cx(body),body.y+250,M14,th.subtle,"İşlem tamamlanana kadar bilgisayarı kapatma.");
    }
    if(stage==RESULT){
        symbol(success?S_CHECK:S_WARNING,cx(body)-24,body.y+45,48,success?th.good:th.bad);
        FMT(label,"%s oluşturuldu",slot_name(selected));
        center(cx(body),body.y+137,B21,th.ink,success?label:"Profil oluşturulamadı");
        paragraph(x+58,body.y+184,w-116,R15,th.subtle,23,success?
            "Oturum açma ekranında bu numarayı seç. Profilin adı ve dosyaları yalnızca parolayla açılır.":
            "Ayrılan alan boş olmayabilir veya diske yazılamamış olabilir. Profiller bölümünden durumu kontrol et.");
        if(success)btn(box(edge-198,by,198,42),RESTART,0,"Profil değiştir",S_RESTART,true,false);
    }
    if(stage==SIGN_OUT){
        symbol(S_RESTART,cx(body)-24,body.y+42,48,th.accent);
        center(cx(body),body.y+142,B21,th.ink,"Oturumunu kapatıp yeniden başlat");
        paragraph(x+57,body.y+187,w-114,R15,th.subtle,23,
            "Açık uygulamalar kapanır. Yeniden başlattığında giriş ekranında başka bir profil seçebilirsin.");
        btn(box(edge-203,by,203,42),NEXT,0,"Yeniden başlat",S_RESTART,true,false);
    }
}
