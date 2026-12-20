#include "sound.h"
#include "network.h"
#include "apps.h"
#include "care.h"
enum { PAGE=1,STYLE,WALL,ACCENT,LIGHT,USER,DESK,DOCK,MOTION,KEYMAP,SPEED,SOUND,TZ,SECONDS,SETUP,HELP,FILES,APPLY,NET,ICONS,GLASS,NET_MODE,IP_FIELD,NET_APPLY,NET_RESET,MASTER,SCALE,CURSOR,CONTRAST,RECOVERY,BACKUP,PROFILES,SECURITY,CARE };
static int page;
static const char *titles[]={"Görünüm","Simgeler ve cam","Masaüstü","Aygıtlar","Tarih ve saat","Depolama","Hakkında","Ethernet","Ekran"};
static int picts[]={S_PALETTE,S_GRID,S_MONITOR,S_KEYBOARD,S_CLOCK,S_DISK,S_INFO,S_NET,S_ZOOM};
static const char *walls[]={"Pruva","Gece","Ege","Lagün"};
static struct {
    int choice,index,caret;
    char value[IP_FIELDS][16];
    bool select;
    const char *error;
} eth;
static void net_field(int i){
    eth.index=i;
    eth.caret=i>=0?(int)strlen(eth.value[i]):0;
    eth.select=eth.caret!=0;
    dirty=true;
}
static void net_open(void){
    memset(&eth,0,sizeof eth);
    eth.choice=prefs.ethernet.mode;
    ipv4_strings(&prefs.ethernet,eth.value);
    if(!*eth.value[IP_LOCAL]&&net.connected){
        COPY(eth.value[IP_LOCAL],net.ip);COPY(eth.value[IP_MASK],net.mask);
        COPY(eth.value[IP_ROUTER],net.gateway);COPY(eth.value[IP_RESOLVER],net.dns);
    }
    if(!*eth.value[IP_MASK])COPY(eth.value[IP_MASK],"255.255.255.0");
    net_field(-1);
}
static void net_choice(int type){
    eth.choice=type;eth.error=NULL;
    net_field(type==ETH_MANUAL?0:-1);
}
static void net_apply(void){
    EthernetConfig next=prefs.ethernet;
    next.mode=eth.choice;
    eth.error=eth.choice==ETH_MANUAL?ipv4_parse(&next,eth.value):NULL;dirty=true;
    if(eth.error){logf_("Ethernet: invalid configuration\n");return;}
    bool changed=memcmp(&prefs.ethernet,&next,sizeof next)!=0;
    prefs.ethernet=next;
    network_refresh();
    net_field(-1);
    if(changed)fs_change();
    if(volume&&fs_dirty&&!fs_save())toast(S_WARNING,"Bağlantı ayarı yalnızca bu oturumda geçerli.");
    else toast(S_CHECK,next.mode==ETH_OFF?"Ethernet kapatıldı.":next.mode==ETH_MANUAL?"IPv4 ayarları uygulandı.":"Otomatik adres isteği yenilendi.");
}
static void network_view(Rect r){
    static const char *const names[]={"IPv4 adresi","Ağ maskesi","Ağ geçidi","DNS sunucusu"};
    static const char *const options[]={"Otomatik · DHCP","Elle","Kapalı"};
    const char *values[]={net.ip,net.mask,net.gateway,net.dns};
    int x=r.x,y=r.y,w=r.w,h=r.h;
    int top=h<355?54:70,step=clamp((h-top-110)/4,32,50);
    bool manual=eth.choice==ETH_MANUAL;
    Rect head=box(x,y,w,top-6);
    card(head,14);
    int mid=cy(head);
    symbol(net.connected?S_NET:S_OFFLINE,x+16,mid-12,24,net.connected?th.good:th.subtle);
    trunc_text(x+52,mid-10,w-214,B14,th.ink,net.available?net.device:"Ethernet");
    char mac[32];
    if(net.available)FMT(mac,"%02X:%02X:%02X:%02X:%02X:%02X",net.mac[0],net.mac[1],net.mac[2],net.mac[3],net.mac[4],net.mac[5]);
    else COPY(mac,"Uyumlu bağdaştırıcı bulunamadı");
    trunc_text(x+52,mid+10,w-170,M13,th.subtle,mac);
    const char *state_=!net.available?"Aygıt yok":net.disabled?"Kapalı":!net.link?"Kablo yok":net.connected?"Bağlı":"Adres bekleniyor";
    endtext(x+w-18,mid,B14,net.connected?th.good:th.subtle,state_);
    y+=top+4;
    Rect choices=box(x,y,w,38);
    rounded(choices,19,th.field,255);
    for(int i=0;i<3;i++){
        int left=x+3+(w-6)*i/3,right_x=x+3+(w-6)*(i+1)/3;
        chip(box(left,y+3,right_x-left,32),NET_MODE,i,options[i],eth.choice==i);
    }
    y+=47;
    for(int i=0;i<IP_FIELDS;i++){
        int py=y+step*i+step/2;
        text(x+5,py,M14,th.subtle,names[i]);
        if(!manual){
            const char *value=eth.choice==ETH_OFF?"":values[i];
            endtext(x+w-15,py,B14,*value?th.ink:th.faint,*value?value:"—");
        }else{
            int width=min(w-136,266);
            Rect field=box(x+w-width,py-(step-4)/2,width,step-4);
            bool focus=eth.index==i;
            rounded(field,10,th.card,255);border(field,10,focus?th.accent:th.line,255);
            const char *value=eth.value[i];
            Rect old=clip;clip=intersect(clip,inset(field,3));
            if(focus&&eth.select)rounded(box(field.x+10,py-10,tw(M14,value)+4,20),4,th.selected,255);
            text(field.x+12,py,M14,*value?th.ink:th.faint,*value?value:i<IP_ROUTER?"Gerekli":"İsteğe bağlı");
            if(focus&&!eth.select&&foreground()==APP_SETTINGS)
                fill(box(field.x+12+twn(M14,value,eth.caret),py-9,1,18),th.accent,255);
            clip=old;hit(field,IP_FIELD,i);
        }
    }
    int footer=bottom(r)-36;
    const char *hint=eth.choice==ETH_DHCP?"Adres ve DNS ağdan alınır.":manual?"Tab ile ilerle. Enter ile uygula.":"Ethernet trafiği durur.";
    if(y+step*4<footer-22)
        trunc_text(x+4,footer-15,w-5,M13,eth.error?th.bad:th.subtle,eth.error?eth.error:hint);
    else if(eth.error)trunc_text(x+4,footer+18,w-140,M13,th.bad,eth.error);
    if(!eth.error||y+step*4<footer-22)btn(box(x,footer,120,36),NET_RESET,0,"Geri al",S_UNDO,false,false);
    const char *accept=eth.choice==ETH_DHCP&&prefs.ethernet.mode==ETH_DHCP?"Yenile":"Uygula";
    btn(box(x+w-126,footer,126,36),NET_APPLY,0,accept,S_CHECK,true,false);
}
static bool net_key(Event e){
    int k=e.key;
    if(k==KEY_ENTER)net_apply();
    else if(k==KEY_ESC)net_open();
    else if(k==KEY_TAB&&eth.choice==ETH_MANUAL){
        int dir=e.mods&MOD_SHIFT?IP_FIELDS-1:1;
        net_field(eth.index<0?0:(eth.index+dir)%IP_FIELDS);
    }else if(eth.index>=0&&k!=KEY_UP&&k!=KEY_DOWN&&!(e.mods&MOD_ALT)){
        if(e.ch>=32&&!(e.mods&MOD_CTRL)&&!((e.ch>='0'&&e.ch<='9')||e.ch=='.'))return true;
        edit_line(e,eth.value[eth.index],16,&eth.caret,&eth.select);eth.error=NULL;dirty=true;
    }else if(k==KEY_LEFT||k==KEY_RIGHT)
        net_choice((eth.choice+(k==KEY_LEFT?2:1))%3);
    else return false;
    return true;
}

void settings_begin(int p){page=clamp(p,0,COUNT(titles)-1);if(page==PREF_NETWORK)net_open();dirty=true;}
void settings_show(int p){launch(APP_SETTINGS,p);}
static void desc(int x,int y,const char *heading,const char *explain){
    text(x,y-10,B15,th.ink,heading);text(x,y+13,R13,th.subtle,explain);
}
static void action_row(Rect r,const char *s,const char *info,int act,bool on){
    card(r,14);desc(r.x+17,cy(r),s,info);
    toggle(inset(r,16),act,0,on);
}
static void choices(Rect r,int action,const char *one,const char *two,int selected){
    rounded(r,r.h/2,th.field,255);
    chip(box(r.x+3,r.y+3,r.w/2-3,r.h-6),action,0,one,!selected);
    chip(box(cx(r),r.y+3,r.w/2-3,r.h-6),action,1,two,selected);
}
static void value_line(int x,int y,int w,const char *s,const char *value){
    text(x,y,M14,th.subtle,s);
    int max_width=w-141;
    if(tw(B14,value)<=max_width)endtext(x+w,y,B14,th.ink,value);
    else trunc_text(x+141,y,max_width,B14,th.ink,value);
}
static void wall_preview(Rect a,int id){
    wallpaper_preview(a,id,11);
}
static void looks(Rect r){
    int x=r.x,y=r.y,w=r.w;
    bool small=r.h<373;
    int ah=small?53:78;
    Rect buttons=box(x,y,w,43);choices(buttons,STYLE,"Açık","Koyu",prefs.dark);
    int label=y+(small?68:82);
    text(x,label,B15,th.ink,"Duvar kâğıdı");
    int gap=12,cell=(w-3*gap)/4;
    for(int i=0;i<4;i++){
        Rect a=box(x+i*(cell+gap),label+24,cell,ah);
        wall_preview(a,i);
        if(i==prefs.wall){
            focus_ring(a,11);
            circle(right(a)-16,a.y+16,10,th.accent,255);
            symbol(S_CHECK,right(a)-23,a.y+9,14,WHITE);
        }else border(a,11,WHITE,is_hot(WALL,i)?255:102);
        center(cx(a),bottom(a)+17,M13,th.subtle,walls[i]);
        hit(box(a.x,a.y,a.w,a.h+26),WALL,i);
    }
    int ya=label+ah+(small?75:90);
    text(x,ya,B15,th.ink,"Vurgu rengi");
    for(int i=0;i<6;i++){
        int px=x+17+i*44,py=ya+37;circle(px,py,14,accents[i],255);
        if(i==prefs.accent){
            symbol(S_CHECK,px-9,py-9,18,WHITE);
            border(box(px-18,py-18,36,36),18,accents[i],231);
        }
        hit(box(px-18,py-18,36,36),ACCENT,i);
    }
    int yb=ya+(small?89:100);
    symbol(S_SUN,x,yb-11,22,th.subtle);text(x+32,yb,B14,th.ink,"Parlaklık");
    draw_slider(box(x+126,yb-16,w-181,32),(prefs.light-20)*100/80,LIGHT);
    char buf[16];FMT(buf,"%%%d",prefs.light);endtext(x+w,yb,M14,th.subtle,buf);
}
/* These are the same live renderer, wallpaper and vector layers as the
 * desktop, not separate preview images. Repaint is immediate. */
static const char *const icon_names[]={"Renkli","Siyah","Beyaz","Şeffaf"};
static const char *const glass_names[]={"Berrak","Buzlu","Opak"};
static void material_choice(int action,int value){
    if(action==ICONS&&value>=0&&value<COUNT(icon_names))prefs.icon_style=value;
    else if(action==GLASS&&value>=0&&value<COUNT(glass_names))glass_finish=prefs.glass=value;
    else return;
    dirty=true;fs_change();
    logf_("Appearance: icons=%u glass=%u\n",prefs.icon_style,prefs.glass);
}
static void materials(Rect r){
    bool small=r.h<380;
    int x=r.x,w=r.w;
    int ph=clamp(r.h*34/100,88,166);
    Rect scene=box(x,r.y,w,ph);
    blit_image(scene,wall,sw,sh,21);
    int apps_[]={I_FILES,I_WEB,I_NOTES,I_PHOTOS,I_CALENDAR,I_MUSIC,I_SETTINGS};
    int n=COUNT(apps_),size=clamp(min((w-86)/n,ph/2-4),33,58),step=size+min(14,size/4);
    int width=n*step+14;
    int selected=prefs.icon_style;
    if(hover.owner==owner&&hover.action==ICONS&&!pointer_buttons)selected=hover.index;
    Rect dock=box(cx(scene)-width/2,cy(scene)-size/2-12,width,size+24);
    int rad=dock.h*40/100;
    shadow(dock,rad,14,83);
    frosted(dock,rad,th.dark?0x10141c:0x344756,th.dark?112:68);
    for(int j=0;j<n;j++){
        int ix=dock.x+7+j*step+(step-size)/2,iy=cy(dock)-size/2;
        shadow(box(ix,iy,size,size),size*27/100,6,65);
        icon_style(apps_[j],ix,iy,size,selected);
    }
    int y=bottom(scene)+(small?22:30);
    text(x,y,B15,th.ink,"Simge stili");
    endtext(right(r),y,M13,th.subtle,"←  →");
    int cw=(w-30)/4,ch=clamp(r.h*23/100,64,104);
    for(int i=0;i<4;i++){
        Rect b=box(x+(cw+10)*i,y+(small?17:22),cw,ch);
        bool current=i==prefs.icon_style;
        bool hot=is_hot(ICONS,i);
        rounded(b,16,hot?th.hover:th.card,242);
        border(b,16,th.line,194);
        if(current)focus_ring(b,16);
        int s=clamp(ch-36,28,50);
        if(i==ICON_CLEAR){
            Rect swatch=box(cx(b)-s/2-6,b.y+(ch-s-20)/2-4,s+12,s+8);
            blit_image(swatch,wall,sw,sh,s/3);
        }
        icon_style(I_FILES,cx(b)-s/2,b.y+(ch-s-20)/2,s,i);
        center(cx(b),bottom(b)-15,current?B13:M13,current&&!th.dark?th.accent:th.ink,icon_names[i]);
        if(current){
            circle(right(b)-12,b.y+12,8,th.accent,255);
            symbol(S_CHECK,right(b)-18,b.y+6,12,WHITE);
        }
        hit(b,ICONS,i);
    }
    y+=ch+(small?40:54);
    text(x,y,B15,th.ink,"Cam yüzeyler");
    endtext(right(r),y,M13,th.subtle,"Boşluk");
    Rect strip=box(x,y+(small?14:19),w,small?38:46);
    rounded(strip,strip.h/2,th.field,246);
    for(int i=0;i<3;i++){
        int sx=strip.x+4+(w-8)*i/3,ex=strip.x+4+(w-8)*(i+1)/3;
        chip(box(sx,strip.y+4,ex-sx,strip.h-8),GLASS,i,glass_names[i],i==prefs.glass);
    }
    if(bottom(strip)+28<=bottom(r)){
        const char *help[]={"Kenarlar arkadaki görüntüyü kırar ve yansıtır.",
            "Arka plan daha yumuşak görünür ve yazılar öne çıkar.",
            "Çubuklar, pencereler ve menüler arka planı örter."};
        text(x+2,bottom(strip)+22,M13,th.subtle,help[clamp(prefs.glass,0,2)]);
    }
}
static void general(Rect r){
    int x=r.x,y=r.y,w=r.w,step=min(92,(r.h-8)/4);
    Rect user=box(x,y,w,step-11);
    card(user,14);
    avatar(x+38,cy(user),20,prefs.name);
    trunc_text(x+76,cy(user)-10,w-214,B16,th.ink,prefs.name);
    text(x+76,cy(user)+13,M13,th.subtle,volume?"Yerel profil":"Deneme profili");
    btn(box(x+w-135,cy(user)-18,119,36),USER,0,"Adı değiştir",S_PEN,false,false);
    action_row(offset(user,0,step),"Masaüstü simgeleri","Kısayolları ve dosyaları göster",DESK,prefs.show_desktop);
    action_row(offset(user,0,2*step),"Küçük simge çubuğu","Alttaki uygulama simgelerini küçült",DOCK,prefs.compact_dock);
    action_row(offset(user,0,3*step),"Hareketi azalt","Üzerine gelinen simgeleri büyütme",MOTION,prefs.reduce_motion);
}
static void devices(Rect r){
    int x=r.x,y=r.y,w=r.w,dy=min(86,(r.h-45)/4);
    text(x,y+10,B15,th.ink,"Klavye düzeni");
    choices(box(x,y+31,w,42),KEYMAP,"Türkçe Q","İngilizce ABD",prefs.us);
    y+=dy+14;
    Rect speed=box(x,y,w,dy-9);
    card(speed,13);
    symbol(S_MOUSE,x+16,cy(speed)-11,22,th.subtle);
    text(x+49,cy(speed),B14,th.ink,"İmleç hızı");
    draw_slider(box(x+156,cy(speed)-14,w-213,28),(prefs.speed-4)*5,SPEED);
    char n[22];FMT(n,"%d",prefs.speed);endtext(x+w-22,cy(speed),M14,th.ink,n);
    y+=dy;
    action_row(box(x,y,w,dy-9),"Sistem sesi",sound_name(),SOUND,!prefs.muted);
    int py=y+dy+17;
    symbol(prefs.muted||!master_level()?S_MUTE:S_SOUND,x+16,py-11,22,th.subtle);
    text(x+49,py,B14,th.ink,"Ses düzeyi");
    int level=prefs.muted?0:master_level();
    draw_slider(box(x+156,py-14,w-213,28),level,MASTER);
    FMT(n,"%%%d",level);endtext(x+w-15,py,M14,th.ink,n);
    int bottom_y=py+46;
    char hw[90];
    FMT(hw,"Klavye   %s     Fare   %s",usb_keyboard?"USB":ps2_keyboard?"PS/2":"Yok",usb_mouse?"USB":ps2_mouse?"PS/2":"Yok");
    text(x,bottom_y,M13,th.subtle,hw);
    text(x,bottom_y+25,M13,th.subtle,web_connected()?"Ağ bağlantısı var":"Ağ bağlantısı yok");
    btn(box(right(r)-135,bottom_y-7,135,39),PAGE,PREF_NETWORK,"Ethernet",S_NET,false,false);
}
static void time_view(Rect r){
    int x=r.x,y=r.y,w=r.w;
    char time[36],day[80],zone[40];clock_text(time,sizeof time,today,true);day_text(day,sizeof day,today,true);
    center(cx(r),y+46,H48,th.ink,time);center(cx(r),y+95,M16,th.subtle,day);
    int t=abs_i(prefs.timezone);
    FMT(zone,"UTC %s%02d:%02d",prefs.timezone<0?"−":"+",t/60,t%60);
    Rect b=box(x,y+132,w,69);card(b,14);
    text(x+16,cy(b),B15,th.ink,"Saat dilimi");
    tool(box(right(b)-211,cy(b)-17,34,34),TZ,-30,S_LEFT,"30 dakika geri",false);
    center(right(b)-117,cy(b),M15,th.ink,zone);
    tool(box(right(b)-50,cy(b)-17,34,34),TZ,30,S_RIGHT,"30 dakika ileri",false);
    action_row(box(x,y+213,w,68),"Saniyeleri göster","Üst çubuktaki saati her saniye yenile",SECONDS,prefs.seconds);
    text(x,y+313,M13,th.subtle,"Donanım saati UTC kabul edilir.");
}
static void change_cursor(int n){
    prefs.cursor_size=clamp(n,0,2);cursor_size=n==2?54:n==1?39:27;
    fs_change();dirty=true;
    logf_("Pointer: size=%d\n",cursor_size);
}
static void display_view(Rect r){
    int x=r.x,y=r.y,w=r.w;
    char screen[56],logical[40];
    FMT(screen,"%u × %u  ·  %s",boot->width,boot->height,boot->efi?"UEFI":"BIOS");
    FMT(logical,"Çalışma alanı   %d × %d",sw,sh);
    value_line(x,y+11,w,"Ekran çözünürlüğü",screen);
    int top=y+min(63,r.h/7);
    text(x,top,B15,th.ink,"Arayüz ölçeği");
    endtext(x+w,top,M13,th.subtle,logical);
    Rect strip=box(x,top+18,w,42);
    rounded(strip,21,th.field,255);
    int a=minimum_scale(),b=maximum_scale(),n=(b-a)/25+1;
    for(int i=0;i<n;i++){
        int v=a+i*25;
        char label[20];FMT(label,"%%%d",v);
        int sx=strip.x+4+(strip.w-8)*i/n,ex=strip.x+4+(strip.w-8)*(i+1)/n;
        chip(box(sx,strip.y+4,ex-sx,strip.h-8),SCALE,v,label,v==screen_scale);
    }
    int line=bottom(strip)+min(35,r.h/12);
    text(x,line,B15,th.ink,"İmleç boyutu");
    endtext(x+w,line,M13,th.subtle,"Boşluk");
    int ch=clamp(r.h-249,76,103);
    static const char *labels[]={"Standart","Büyük","Çok büyük"};
    static const int sizes[]={27,39,54};
    for(int i=0;i<3;i++){
        Rect tile=box(x+(w+10)*i/3,line+17,(w+10)/3-10,ch);
        bool selected=prefs.cursor_size==i;
        rounded(tile,16,is_hot(CURSOR,i)?th.hover:th.card,238);
        border(tile,16,selected?th.accent:th.line,232);
        if(selected)border(inset(tile,1),15,th.accent,214);
        int d=min(ch-32,sizes[i]);
        icon(I_CURSOR,cx(tile)-d/2,tile.y+(ch-23-d)/2,d);
        center(cx(tile),bottom(tile)-17,B13,th.ink,labels[i]);
        hit(tile,CURSOR,i);
    }
    int next=line+ch+33;
    action_row(box(x,next,w,min(73,bottom(r)-next)),"Yüksek karşıtlık",
               "Metni ve kenarları belirginleştir",CONTRAST,prefs.contrast);
}
/* Storage planning only changes on commit. Keep it off the redraw path. */
static u64 retained_space(void){
    static u64 generation,held;
    static Drive *owner;
    static unsigned profile;
    if(!volume||fs_dirty||fs_failed)return 0;
    if(owner!=volume||profile!=active_profile||generation!=fs_generation){
        StoreSpace report;
        if(!care_space(&report))return 0;
        generation=fs_generation;owner=volume;profile=active_profile;held=report.retained;
    }
    return held;
}
static void storage(Rect r){
    int x=r.x,y=r.y,w=r.w;
    Rect b=box(x,y,w,123);card(b,15);
    app_icon(I_DISK,x+16,y+16,49);
    text(x+80,y+29,B16,th.ink,volume?(fs_encrypted?"PruvaFS   ·   Şifreli":"PruvaFS   ·   Parolasız"):"Geçici depolama");
    u64 held=retained_space(),used=fs_used(),capacity=fs_capacity();
    char amount[40],total[40],subtitle[136];
    fs_size(amount,sizeof amount,used);fs_size(total,sizeof total,capacity);
    FMT(subtitle,"%s kullanılıyor   ·   %s kapasite",amount,total);
    trunc_text(x+80,y+54,w-92,M13,th.subtle,subtitle);
    Rect bar=box(x+20,y+86,w-40,9);rounded(bar,5,th.line,255);
    if(held){
        int occupied=(int)((u64)bar.w*(used+held)/capacity);
        rounded(box(bar.x,bar.y,max(5,occupied),bar.h),5,th.dark?0xedb974:0xb96611,255);
        fs_size(amount,sizeof amount,held);
        FMT(subtitle,"%s önceki kayıt için ayrıldı",amount);
        trunc_text(x+20,y+108,w-40,M12,th.subtle,subtitle);
    }
    bar.w=max(4,(int)((u64)bar.w*used/capacity));rounded(bar,5,th.accent,255);
    int j=0;for(int i=FS_FIRST;i<FS_MAX;i++)if(node(i))j++;
    char count[40];FMT(count,"%d / %d",j,FS_MAX-FS_FIRST);
    value_line(x+4,y+155,w-8,"Öğe sayısı",count);
    if(volume){
        char detail[92];FMT(detail,"%s   ·   %s",volume->bus,volume->model);
        value_line(x+4,y+193,w-8,"Disk",detail);
        value_line(x+4,y+231,w-8,"Kayıt durumu",fs_failed?"Kayıt hatası":fs_dirty?"Kaydediliyor":"Kaydedildi");
    }else paragraph(x+4,y+198,w-8,R14,fs_failed?th.bad:th.subtle,22,fs_failed?
        "Disk açılamadığı için dosyalar yalnızca bellekte tutuluyor. Kapatırsan değişiklikler silinir.":
        "Oturumunu kapatınca dosyaların silinir. Açık oturumdaki dosyalarını kalıcı olarak saklamak için Pruva’yı boş bir diske kur.");
    if(volume){
        btn(box(x,y+278,164,40),CARE,0,"Alanı yönet   F7",S_DISK,false,false);
        if(w>=508)btn(box(x+173,y+278,145,40),FILES,0,"Dosyaları aç",S_FOLDER,false,false);
    }else btn(box(x,y+278,163,40),FILES,0,"Dosyaları aç",S_FOLDER,false,false);
    if(!payload->installed)btn(box(right(b)-172,y+278,172,40),SETUP,0,"Pruva’yı kur",S_DOWNLOAD,true,false);
    if(volume)btn(box(right(b)-172,y+278,172,40),APPLY,0,"Şimdi kaydet",S_SAVE,true,false);
}
static void about(Rect r){
    int x=r.x,y=r.y,w=r.w;int step=min(43,(r.h-140)/5);
    app_icon(I_HOME,x,y,72);text(x+90,y+24,B26,th.ink,"Pruva");
    text(x+90,y+53,M14,th.subtle,PRUVA_VERSION "   ·   Masaüstü");
    char buf[100];int line=y+107;
    FMT(buf,"x86-64  ·  %s",boot->efi?"UEFI":"BIOS");
    value_line(x,line,w,"Açılış",buf);
    value_line(x,line+step,w,"İşlemci",cpu_name);
    FMT(buf,"%lu MiB",boot->memory_bytes>>20);value_line(x,line+step*2,w,"Fiziksel bellek",buf);
    FMT(buf,"%u MiB",boot->arena_mib);value_line(x,line+step*3,w,"Çekirdek alanı",buf);
    FMT(buf,"%d × %d  ·  32 bit",sw,sh);value_line(x,line+step*4,w,"Ekran",buf);
    btn(box(x,line+step*5+2,154,39),HELP,0,"Kılavuzu aç",S_HELP,false,false);
}
void settings_draw(Rect r){
    int side=r.w<750?179:206;
    window_paper(r,side);
    Rect l=box(r.x,r.y,side,r.h),old=clip;
    clip=intersect(clip,l);rounded(box(l.x,l.y-18,l.w+20,l.h+18),18,th.sidebar,65);clip=old;
    int step=min(47,(r.h-72)/COUNT(titles));
    for(int i=0;i<COUNT(titles);i++)sidebar_row(box(l.x+12,l.y+20+step*i,l.w-24,step-4),PAGE,i,picts[i],titles[i],page==i);
    text(r.x+24,bottom(r)-33,M13,th.subtle,RELEASE);
    int x=r.x+side+27,y=r.y+36,w=r.w-side-54;
    text(x,y,B24,th.ink,titles[page]);
    Rect body=box(x,y+38,w,r.h-88);
    switch(page){
        case PREF_LOOK:
            btn(box(right(body)-160,y-17,160,34),PAGE,PREF_GLASS,"Simgeler ve cam",S_GRID,false,false);
            looks(body);break;
        case PREF_GLASS:materials(body);break;
        case PREF_GENERAL:
            if(volume&&profile_count()>1)btn(box(right(body)-151,y-17,151,34),PROFILES,0,"Profiller   F9",S_USER,false,false);
            if(fs_encrypted)btn(box(right(body)-(profile_count()>1?314:155),y-17,155,34),SECURITY,0,"Güvenlik   F5",S_LOCK,false,false);
            general(body);break;
        case PREF_DISPLAY:display_view(body);break;
        case PREF_DEVICES:devices(body);break;
        case PREF_TIME:time_view(body);break;
        case PREF_STORAGE:
            if(volume){
                btn(box(right(body)-271,y-17,124,34),BACKUP,0,"Yedek   F9",S_LOCK,false,false);
                btn(box(right(body)-139,y-17,139,34),RECOVERY,0,"Kurtarma   F8",S_RESTORE,false,false);
            }
            storage(body);break;
        case PREF_ABOUT:about(body);break;
        case PREF_NETWORK:
            btn(box(right(body)-128,y-17,128,34),NET,0,"Pusula",S_GLOBE,false,false);
            network_view(body);break;
    }
}
static bool change_name(int i,const char *name){
    (void)i;
    if(!valid_name(name)||strlen(name)>=sizeof prefs.name){modal_error("Bu ad çok uzun veya geçersiz.");return false;}
    COPY(prefs.name,name);fs_change();return true;
}
void settings_event(Event e,Hit h){
    if(e.type==EV_KEY){
        if(page==PREF_NETWORK&&net_key(e))return;
        if(page==PREF_GENERAL&&fs_encrypted&&e.key==KEY_F5){security_open();return;}
        if(page==PREF_GENERAL&&volume&&profile_count()>1&&e.key==KEY_F9){profiles_open();return;}
        if(page==PREF_STORAGE&&volume&&e.key==KEY_F9){backup_screen();return;}
        if(page==PREF_STORAGE&&volume&&e.key==KEY_F7){care_open();return;}
        if(page==PREF_STORAGE&&volume&&e.key==KEY_F8){maintain_open();return;}
        if(e.key==KEY_UP||e.key==KEY_DOWN||e.key==KEY_TAB){
            bool back=e.key==KEY_UP||(e.key==KEY_TAB&&(e.mods&MOD_SHIFT));
            settings_begin((page+(back?COUNT(titles)-1:1))%COUNT(titles));
        }
        if(e.key>=KEY_1&&e.key<=KEY_9)settings_begin(e.key-KEY_1);
        if(page==PREF_LOOK&&e.key==KEY_SPACE)switch_look();
        if(page==PREF_DISPLAY){
            if(e.key==KEY_LEFT||e.key==KEY_RIGHT)display_change(screen_scale+(e.key==KEY_LEFT?-25:25));
            if(e.key==KEY_SPACE)change_cursor((prefs.cursor_size+1)%3);
            if(e.key==KEY_C){prefs.contrast=!prefs.contrast;theme_set(prefs.dark,prefs.accent);fs_change();}
        }
        if(page==PREF_GLASS){
            if(e.key==KEY_LEFT||e.key==KEY_RIGHT)
                material_choice(ICONS,(prefs.icon_style+(e.key==KEY_LEFT?3:1))%4);
            if(e.key==KEY_SPACE)material_choice(GLASS,(prefs.glass+1)%3);
        }
        return;
    }
    if((e.type==EV_PRESS||e.type==EV_MOVE||e.type==EV_RELEASE)&&(h.action==SPEED||h.action==LIGHT||h.action==MASTER)){
        int p=100*clamp(e.x-h.r.x-7,0,h.r.w-14)/(h.r.w-14);
        if(h.action==LIGHT)set_light(20+p*80/100);
        else if(h.action==MASTER)master_volume(p);
        else{pointer_speed=prefs.speed=4+p/5;fs_change();dirty=true;}
        return;
    }
    if(e.type!=EV_RELEASE||e.button!=1)return;
    int i=h.index;dirty=true;
    switch(h.action){
        case PAGE:settings_begin(i);return;
        case SCALE:display_change(i);return;
        case CURSOR:change_cursor(i);return;
        case CONTRAST:prefs.contrast=!prefs.contrast;theme_set(prefs.dark,prefs.accent);break;
        case NET_MODE:net_choice(i);return;
        case IP_FIELD:net_field(i);return;
        case NET_APPLY:net_apply();return;
        case NET_RESET:net_open();return;
        case ICONS:case GLASS:material_choice(h.action,i);return;
        case STYLE:if(i!=prefs.dark)switch_look();return;
        case WALL:prefs.wall=i;set_wallpaper(i);break;
        case ACCENT:prefs.accent=i;theme_set(prefs.dark,i);break;
        case USER:prompt("Profil adını değiştir","Bu bilgisayarda görünecek adın.",prefs.name,"Kaydet",0,change_name);return;
        case DESK:prefs.show_desktop=!prefs.show_desktop;break;
        case DOCK:prefs.compact_dock=!prefs.compact_dock;resize_windows(sw,sh);break;
        case MOTION:prefs.reduce_motion=!prefs.reduce_motion;break;
        case KEYMAP:prefs.us=i;layout_us=i;break;
        case SOUND:master_mute();return;
        case TZ:prefs.timezone=clamp(prefs.timezone+i,-720,840);today=get_date(prefs.timezone);break;
        case SECONDS:prefs.seconds=!prefs.seconds;break;
        case SETUP:open_setup();return;
        case RECOVERY:maintain_open();return;
        case BACKUP:backup_screen();return;
        case PROFILES:profiles_open();return;
        case SECURITY:security_open();return;
        case CARE:care_open();return;
        case FILES:launch(APP_FILES,0);return;
        case HELP:launch(APP_GUIDE,0);return;
        case NET:launch(APP_WEB,-1);return;
        case APPLY:
            if(save_changes())toast(S_CHECK,"Değişiklikler kaydedildi.");
            else toast(S_WARNING,"Tüm değişiklikler kaydedilemedi.");
            return;
        default:return;
    }
    fs_change();
}
