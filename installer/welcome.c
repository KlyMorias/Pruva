#include "setup.h"

/* This sheet is always dark enough for white type, including in front of
 * a bright user-selected picture. The desktop theme is independent. */
enum { TEST=1,SETUP,LAYOUT,APPEAR,POWER,RECOVERY,THEME,WALL,STYLE,MATERIAL,DONE,CANCEL };
enum { ICE=0xd6e6f1,SEA=0x0d293b };
static int focus,section;
static bool customizing;
static Preferences original;
static void ring(Rect r,int rad){
    border(inset(r,-3),rad+3,WHITE,235);
    border(inset(r,-4),rad+4,0xa5dcff,99);
}
static void option(Rect r,int act,int icon_id,const char *title,const char *hint,bool main){
    bool hot=is_hot(act,0),down=hot&&is_down(act,0);
    Color ink=main?SEA:WHITE,desc=main?0x36546b:ICE;
    if(main){
        shadow(r,21,15,61);
        frosted(r,21,0xf8fcff,down?213:hot?254:242);
        border(r,21,WHITE,160);
    }else{
        rounded(r,21,0xd8ecff,down?34:hot?62:30);
        border(r,21,WHITE,hot?157:78);
        border(inset(r,1),20,0x071a30,19);
    }
    symbol(icon_id,r.x+20,cy(r)-13,26,ink);
    text(r.x+62,cy(r)-11,B17,ink,title);
    text(r.x+62,cy(r)+14,M13,desc,hint);
    const char *key=main?"Enter":"F2";
    int w=tw(M12,key)+19;
    Rect tag=box(right(r)-w-19,cy(r)-12,w,25);
    rounded(tag,7,ink,main?15:19);border(tag,7,ink,main?33:75);
    center(cx(tag),cy(tag),M12,ink,key);
    if(focus==act)ring(r,21);
    hit(r,act,0);
}
static void oval(Rect r,int act,int sym,const char *label,bool active){
    if(active)rounded(r,r.h/2,WHITE,235);
    else if(is_hot(act,0))rounded(r,r.h/2,WHITE,29);
    label_icon(r,sym,M14,active?SEA:WHITE,label);
    if(focus==act)ring(r,r.h/2);
    hit(r,act,0);
}
static void choices(Rect r,int action,int number,int current,const char **names){
    rounded(r,r.h/2,0x031222,93);border(r,r.h/2,WHITE,43);
    for(int i=0;i<number;i++){
        Rect cell=box(r.x+3+i*(r.w-6)/number,r.y+3,(r.w-6)/number,r.h-6);
        bool on=i==current;
        if(on||is_hot(action,i))rounded(cell,cell.h/2,WHITE,on?236:31);
        label_icon(cell,action==THEME?(i?S_SLEEP:S_SUN):0,on?B14:M14,on?SEA:WHITE,names[i]);
        hit(cell,action,i);
    }
    if(section==action)ring(r,r.h/2);
}
static void personalize(Rect p){
    static const char *themes[]={"Açık","Koyu"};
    static const char *styles[]={"Renkli","Siyah","Beyaz","Şeffaf"};
    static const char *materials[]={"Berrak","Buzlu","Opak"};
    int x=p.x+36,y=p.y,w=p.w-72;
    text(x,y+50,B26,WHITE,"Görünüm");
    oval(box(x+w-196,y+31,96,38),CANCEL,0,"Vazgeç",false);
    oval(box(x+w-92,y+31,92,38),DONE,S_CHECK,"Bitti",true);
    choices(box(x,y+87,w,42),THEME,2,prefs.dark,themes);
    text(x,y+163,B15,WHITE,"Duvar kâğıdı");endtext(x+w,y+163,M13,ICE,"F5");
    text(x,y+277,B15,WHITE,"Simgeler");endtext(x+w,y+277,M13,ICE,"F6");
    for(int i=0;i<4;i++){
        int width=(w-36)/4;
        Rect a=box(x+(width+12)*i,y+185,width,57);
        wallpaper_preview(a,i,13);
        border(a,13,WHITE,80);
        if(i==prefs.wall)ring(a,13);
        if(is_hot(WALL,i))rounded(a,13,WHITE,30);
        hit(a,WALL,i);
        Rect b=box(a.x,y+299,width,84);
        bool on=i==prefs.icon_style;
        if(on||is_hot(STYLE,i))rounded(b,17,WHITE,on?37:21);
        if(on)border(b,17,WHITE,202);
        icon_style(I_FILES,cx(b)-22,b.y+7,44,i);
        center(cx(b),b.y+66,on?B13:M13,WHITE,styles[i]);
        hit(b,STYLE,i);
    }
    if(section==WALL||section==STYLE){
        int line=section==WALL?163:277;
        symbol(S_LEFT,x+w-73,y+line-7,14,ICE);symbol(S_RIGHT,x+w-53,y+line-7,14,ICE);
    }
    text(x,y+413,B15,WHITE,"Cam yüzeyler");endtext(x+w,y+413,M13,ICE,"F7");
    choices(box(x,y+435,w,42),MATERIAL,3,prefs.glass,materials);
}
void welcome_draw(void){
    owner=OWNER_WELCOME;
    int w=min(498,sw-60),h=510;
    int x=clamp((sw-990)/2,40,sw/6),y=(sh-h)/2;
    Rect p=box(x,y,w,h);
    shadow(p,36,47,88);
    frosted(p,36,th.dark?0x091929:0x113547,th.dark?130:107);
    border(p,36,0xe4f9ff,54);
    if(customizing){personalize(p);return;}
    int l=x+38,r=x+w-38,cw=r-l;
    symbol(I_PRUVA,l-4,y+34,43,WHITE);
    text(l+48,y+56,B22,WHITE,"Pruva");
    Rect theme=box(r-141,y+36,141,38);
    rounded(theme,19,WHITE,21);border(theme,19,WHITE,44);
    oval(theme,APPEAR,S_PALETTE,"Görünüm",false);
    text(l-1,y+140,H40,WHITE,"Hoş geldin");
    paragraph(l,y+184,cw-8,R16,ICE,24,"Masaüstünü doğrudan açabilir veya Pruva’yı boş bir diske kurabilirsin.");
    option(box(l,y+243,cw,76),TEST,S_MONITOR,"Masaüstünü aç","Bu oturumu bellekte çalıştır",true);
    option(box(l,y+332,cw,76),SETUP,S_DOWNLOAD,"Pruva’yı kur","Dosyalarını ve ayarlarını kalıcı olarak sakla",false);
    int by=y+h-51;
    oval(box(l-12,by-18,143,36),LAYOUT,S_KEYBOARD,layout_us?"İngilizce ABD":"Türkçe Q",false);
    oval(box(l+151,by-18,152,36),RECOVERY,S_RESTORE,"Kurtarma   F8",false);
    Rect pw=box(r-38,by-19,38,38);
    rounded(pw,19,WHITE,is_hot(POWER,0)?52:21);border(pw,19,WHITE,43);
    symbol(S_POWER,cx(pw)-10,by-10,20,WHITE);
    tip(pw,POWER,0,"Bilgisayarı kapat");
    if(focus==POWER)ring(pw,19);
}
static void apply(int which,int value){
    section=which;
    if(which==THEME)prefs.dark=value;
    if(which==WALL)prefs.wall=value;
    if(which==STYLE)prefs.icon_style=value;
    if(which==MATERIAL)prefs.glass=value;
    apply_preferences();
    logf_("Welcome: theme=%d wall=%d icons=%d glass=%d\n",prefs.dark,prefs.wall,prefs.icon_style,prefs.glass);
}
static void cycle(int which,int direction){
    int values[]={prefs.dark,prefs.wall,prefs.icon_style,prefs.glass},sizes[]={2,4,4,3};
    int i=which-THEME;
    if(i>=0&&i<4)apply(which,(values[i]+sizes[i]+direction)%sizes[i]);
}
void welcome_input(Event e,Hit h){
    int act=0;
    if(e.type==EV_RELEASE&&e.button==1&&h.owner==OWNER_WELCOME)act=h.action;
    if(customizing){
        if(e.type==EV_KEY){
            if(e.key==KEY_ESC)act=CANCEL;
            if(e.key==KEY_ENTER)act=DONE;
            if(e.key==KEY_F4)cycle(THEME,1);
            if(e.key==KEY_F5)cycle(WALL,1);
            if(e.key==KEY_F6)cycle(STYLE,1);
            if(e.key==KEY_F7)cycle(MATERIAL,1);
            if(e.key==KEY_SPACE||e.key==KEY_RIGHT||e.key==KEY_LEFT)cycle(section,e.key==KEY_LEFT?-1:1);
            if(e.key==KEY_TAB||e.key==KEY_UP||e.key==KEY_DOWN){
                bool back=e.key==KEY_UP||(e.key==KEY_TAB&&(e.mods&MOD_SHIFT));
                section=THEME+(section-THEME+(back?3:1))%4;dirty=true;
            }
        }
        if(act>=THEME&&act<=MATERIAL)apply(act,h.index);
        if(act==CANCEL||act==DONE){
            if(act==CANCEL)prefs=original;
            customizing=false;focus=0;apply_preferences();
        }
        return;
    }
    if(e.type==EV_KEY){
        if(e.key==KEY_TAB||e.key==KEY_DOWN||e.key==KEY_UP){
            int d=e.key==KEY_UP||e.mods&MOD_SHIFT?-1:1;
            focus=focus?1+(focus-1+d+6)%6:1;dirty=true;return;
        }
        if(e.key==KEY_ENTER||e.key==KEY_SPACE)act=focus?focus:TEST;
        if(e.key==KEY_F2)act=SETUP;
        if(e.key==KEY_F3)act=LAYOUT;
        if(e.key==KEY_F4)cycle(THEME,1);
        if(e.key==KEY_F6)act=APPEAR;
        if(e.key==KEY_F8)act=RECOVERY;
    }
    if(act){
        focus=0;dirty=true;
        if(act==APPEAR){original=prefs;customizing=true;section=STYLE;}
        if(act==TEST)enter_desktop();
        if(act==RECOVERY)maintain_open();
        if(act==SETUP)open_setup();
        if(act==POWER)ask_power();
        if(act==LAYOUT){layout_us=!layout_us;prefs.us=layout_us;}
        logf_("Welcome selection %d\n",act);
    }
}
