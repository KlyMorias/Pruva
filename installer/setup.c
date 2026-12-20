#include "apps.h"
#include "lock.h"
enum {DISKS,PERSON,CONFIRM,WORK,FINISH,FAILED};
enum {BACK=1,NEXT,CHOOSE,NAME,KBD,LOOK,ACCEPT,EXIT_BTN,HALT,REBOOT,RESCAN,ABORT,SCROLL,SECURITY,SECRET,ICON_STYLE,GLASS_LEVEL,PROFILES};
static bool available[MAX_DRIVES],accepted,select_name,from_desktop;
static int selected,step,first,focus,last_drawn;
static Preferences profile;
static unsigned profile_slots;
static bool sec_panel,encrypted,deriving;
static int progress_value;
static Secret phrase[2];
static VaultKey key;
static void reset_encryption(void);
static char error[128];
static void scan(void){
    selected=-1;first=0;
    for(int i=0;i<drive_count;i++)available[i]=disk_probe_blank(&drives[i]);
}
void open_setup(void){
    if(payload->installed||volume)return;
    from_desktop=ui_mode==MODE_DESKTOP;
    if(from_desktop){
        if(!recorder_finish()||!flush_editors()){
            toast(S_WARNING,"Kurulumdan önce açık dosyalarını kaydet.");return;
        }
        video_pause();music_stop();
    }
    reset_encryption();profile=prefs;
    if(!strcmp(profile.name,"Misafir"))COPY(profile.name,"Pruva");
    ui_mode=MODE_SETUP;step=DISKS;focus=0;accepted=false;select_name=true;error[0]=0;
    scan();dirty=true;logf_("SETUP disk selection\n");
}
static void leave(void){
    reset_encryption();
    if(job.phase==INST_SCAN||job.phase==INST_ERROR)install_cancel();
    layout_us=prefs.us;
    theme_set(prefs.dark,prefs.accent);glass_finish=prefs.glass;
    ui_mode=from_desktop?MODE_DESKTOP:MODE_WELCOME;
    dirty=true;
}
static void disc_info(int idx,char *s,int cap){
    Drive *d=drives+idx;char size[28];disk_capacity(size,sizeof size,d->sectors);
    fmt(s,cap,"Disk %d   ·   %s   ·   %s%s",idx+1,d->bus,size,d->logical_bytes==4096?"   ·   4Kn / UEFI":"");
}
static void row(Rect r,int idx,bool chosen,bool locked){
    Drive *d=drives+idx;
    Color ink=locked?th.faint:th.ink;
    rounded(r,14,chosen?th.selected:is_hot(CHOOSE,idx)&&!locked?th.hover:th.card,255);
    border(r,14,chosen?th.accent:th.line,255);
    if(chosen)border(inset(r,1),13,th.accent,158);
    app_icon(I_DISK,r.x+14,r.y+(r.h-40)/2,40);
    char summary[112];disc_info(idx,summary,sizeof summary);
    trunc_text(r.x+64,cy(r)-11,r.w-122,B15,ink,d->model[0]?d->model:"Depolama aygıtı");
    trunc_text(r.x+64,cy(r)+12,r.w-114,M13,th.subtle,summary);
    if(locked)symbol(S_LOCK,right(r)-37,cy(r)-10,20,th.faint);
    else if(chosen){circle(right(r)-28,cy(r),11,th.accent,255);symbol(S_CHECK,right(r)-36,cy(r)-8,16,WHITE);}
    else{border(box(right(r)-37,cy(r)-9,18,18),9,th.faint,200);}
    if(!locked)hit(r,CHOOSE,idx);
}
static void selection(Rect r){
    int x=r.x,y=r.y,w=r.w;
    text(x,y,B28,th.ink,"Kurulum diskini seç");
    paragraph(x,y+40,w,R15,th.subtle,22,"Tamamen boş bir disk seç. En az 128 MiB alan gerekir. 4Kn diskler için UEFI ve en az 384 MiB gerekir.");
    int top=y+96;
    if(!drive_count){
        Rect card1=box(x,top,w,176);card(card1,16);
        symbol(S_DISK,cx(r)-18,top+24,36,th.faint);
        center(cx(r),top+92,B17,th.ink,"Uygun disk bulunamadı");
        center(cx(r),top+123,M14,th.subtle,"IDE, SATA, NVMe veya VirtIO disk bağla.");
        center(cx(r),top+148,M13,th.faint,"Deneme oturumu için diske ihtiyacın yok.");
    }else{
        for(int j=0;j<3&&j+first<drive_count;j++){
            int idx=first+j;
            row(box(x,top+j*79,w-(drive_count>3?30:0),70),idx,selected==idx,!available[idx]);
        }
        if(drive_count>3){
            tool(box(right(r)-28,top+3,28,30),SCROLL,-1,S_UP,"Önceki diskler",false);
            tool(box(right(r)-28,top+192,28,30),SCROLL,1,S_DOWN,"Sonraki diskler",false);
        }
        if(selected>=0&&drives[selected].serial[0]){
            char buf[80];FMT(buf,"Seri numarası   %s",drives[selected].serial);
            text(x,top+246,M13,th.faint,buf);
        }else text(x,top+246,M13,th.faint,"Kilitli diskler dolu, çok küçük veya okunamıyor.");
    }
}
static void reset_fields(void){
    secure_erase(phrase,sizeof phrase);derive_cancel();deriving=false;progress_value=0;
}
static void reset_encryption(void){
    reset_fields();encrypted=false;sec_panel=false;secure_erase(&key,sizeof key);
}
static void secret_view(Rect r){
    int x=r.x,y=r.y,w=r.w;
    text(x,y,B28,th.ink,"Dosyalarını şifrele");
    paragraph(x,y+40,w,R15,th.subtle,22,"En az 12 karakterli bir parola belirle. Parolanı unutursan dosyalarını kurtaramazsın.");
    if(deriving){
        text(x,y+147,B18,th.ink,"Şifreleme anahtarı hazırlanıyor…");
        Rect bar=box(x,y+186,w,9);rounded(bar,5,th.line,255);
        bar.w=max(5,w*progress_value/100);rounded(bar,5,th.accent,255);
        char str[32];FMT(str,"%%%d",progress_value);
        endtext(right(r),y+222,B14,th.subtle,str);
    }else{
        text(x,y+110,B14,th.ink,"Parola");
        endtext(right(r),y+110,M13,th.subtle,input_caps()?"Büyük harf kilidi açık":profile.us?"İngilizce ABD":"Türkçe Q");
        secret_field(box(x,y+129,w,46),SECRET,0,phrase,focus==0,false);
        text(x,y+207,B14,th.ink,"Parolayı doğrula");
        secret_field(box(x,y+226,w,46),SECRET,1,phrase+1,focus==1,false);
    }
    paragraph(x,y+308,w,R14,th.subtle,21,"Kullanıcı dosyaların ve profilin şifrelenir. PRUVAPAY alanına dışa aktardığın kopyalar şifrelenmez.");
}
static void person(Rect r){
    if(sec_panel){secret_view(r);return;}
    int x=r.x,y=r.y,w=r.w;
    text(x,y,B28,th.ink,"Pruva’yı kişiselleştir");
    text(x,y+40,R15,th.subtle,"Bu bilgisayar için yerel bir profil oluştur.");
    text(x,y+81,B14,th.ink,"Görünen ad");
    Rect n=box(x,y+100,w,44);card(n,8);
    if(focus==0)border(n,8,th.accent,255);
    symbol(S_USER,x+14,n.y+12,20,th.faint);
    int len=tw(M16,profile.name);
    if(focus==0&&select_name&&len)rounded(box(x+43,n.y+8,len+4,28),4,th.accent,65);
    text(x+45,cy(n),M16,th.ink,profile.name);
    if(focus==0&&!select_name)fill(box(x+47+len,n.y+11,2,22),th.accent,255);
    hit(n,NAME,0);
    text(x,y+173,B14,th.ink,"Klavye");
    Rect kb=box(x,y+191,w,40);rounded(kb,20,th.field,255);
    chip(box(x+3,kb.y+3,w/2-3,34),KBD,0,"Türkçe Q",!profile.us);
    chip(box(x+w/2,kb.y+3,w/2-3,34),KBD,1,"İngilizce ABD",profile.us);
    if(focus==1)focus_ring(kb,12);
    text(x,y+260,B14,th.ink,"Görünüm");
    Rect look=box(x,y+278,w,40);rounded(look,20,th.field,255);
    chip(box(x+3,look.y+3,w/2-3,34),LOOK,0,"Açık",!profile.dark);
    chip(box(x+w/2,look.y+3,w/2-3,34),LOOK,1,"Koyu",profile.dark);
    if(focus==2)focus_ring(look,12);
    Rect choice=box(x,y+336,w,40);
    if(focus==3)focus_ring(choice,11);
    symbol(S_LOCK,x,cy(choice)-9,18,encrypted?th.good:th.subtle);
    text(x+27,cy(choice),M14,encrypted?th.good:th.subtle,encrypted?"Şifreleme açık":"Parolasız profil");
    btn(box(right(r)-218,choice.y,218,40),SECURITY,0,encrypted?"Parolayı kaldır   ·   F5":"Parola ekle   ·   F5",0,false,false);
}
static void confirm(Rect r){
    int x=r.x,y=r.y,w=r.w;
    text(x,y,B28,th.ink,"Son kontrol");
    text(x,y+40,R15,th.subtle,"Onayından sonra diskin tamamı taranacak.");
    Rect b=box(x,y+78,w,158);
    card(b,16);
    Drive *d=drives+selected;
    char info[120];disc_info(selected,info,sizeof info);
    icon_style(I_DISK,x+18,b.y+16,48,profile.icon_style);
    trunc_text(x+80,b.y+28,w-95,B16,th.ink,d->model);
    trunc_text(x+80,b.y+52,w-95,M14,th.subtle,info);
    fill(box(x+19,b.y+78,w-38,1),th.line,255);
    text(x+20,b.y+102,M14,th.subtle,"Seri numarası");endtext(right(b)-20,b.y+102,B14,th.ink,*d->serial?d->serial:"Bilinmiyor");
    text(x+20,b.y+132,M14,th.subtle,encrypted?"Profil   ·   Şifreli":"Profil   ·   Parolasız");endtext(right(b)-20,b.y+132,B14,th.ink,profile.name);
    unsigned limit=plan_limit(disk_plan(d));
    if(limit>1){
        char size[38],help[128];
        u64 room=plan_end(disk_plan(d),profile_slots,0)-plan_store(disk_plan(d),profile_slots,0);
        disk_capacity(size,sizeof size,room/(128+disk_plan(d).unit)*128);
        FMT(help,"Ek depolama    ·    %s / profil",size);
        trunc_text(x,y+271,w-174,M14,th.ink,help);
        FMT(info,"%u profil   ·   F4",profile_slots);
        btn(box(right(r)-162,y+251,162,39),PROFILES,0,info,S_USER,false,false);
        paragraph(x,y+306,w,R14,th.subtle,20,profile_slots==1?
            "GPT, sistem, profil ve paylaşım alanları oluşturulacak. Ek profiller için şimdi yer ayırabilirsin.":
            "Alan eşit bölünecek. Diğer profilleri kurulumdan sonra Ayarlar → Masaüstü bölümünde ekleyebilirsin.");
    }else paragraph(x,y+266,w,R14,th.subtle,21,"GPT, sistem, profil ve paylaşım alanları oluşturulacak. Bu oturumdaki dosyaların da taşınacak.");
    Rect check=box(x,y+(limit>1?350:320),w,43);
    Rect c=box(x+2,cy(check)-11,22,22);
    rounded(c,6,accepted?th.accent:th.card,255);border(c,6,accepted?th.accent:th.faint,255);
    if(accepted)symbol(S_CHECK,c.x+2,c.y+2,18,WHITE);
    text(x+37,cy(check),B14,th.ink,"Seçtiğim boş diske kurulumu onaylıyorum.");
    hit(check,ACCEPT,0);
}
static void progress(Rect r){
    const char *titles[]={"","Disk taranıyor","Pruva yazılıyor","Dosyalar doğrulanıyor","Profil kaydediliyor","Açılış hazırlanıyor","Pruva hazır","Kurulum durdu"};
    int x=r.x,y=r.y,w=r.w;
    app_icon(step==FINISH?I_HOME:I_SETUP,x,y+16,72);
    text(x,y+129,B28,th.ink,titles[job.phase]);
    if(step==WORK){
        Rect bar=box(x,y+186,w,10);
        rounded(bar,5,th.line,255);bar.w=bar.w*job.percent/100;
        rounded(bar,5,th.accent,255);
        char percent[20];FMT(percent,"%%%d",job.percent);
        endtext(right(r),y+222,B15,th.subtle,percent);
        if(job.phase==INST_SCAN){
            char buf[128];FMT(buf,"%lu / %lu MiB tarandı",job.checked/2048,job.total/2048);
            text(x,y+222,M14,th.subtle,buf);
        }
        paragraph(x,y+286,w,R15,th.subtle,23,job.phase==INST_SCAN?
            "Boş olduğundan emin olmak için diski baştan sona okuyoruz. Bu işlem büyük disklerde uzun sürebilir.":
            "Kurulum bitene kadar bilgisayarını açık tut ve depolama aygıtlarını çıkarma.");
    }else if(step==FINISH){
        paragraph(x,y+188,w,R16,th.subtle,25,drives[selected].logical_bytes==4096?
            "4Kn disk doğrulandı. Kurulum ortamını çıkar ve UEFI açılış menüsünden Pruva’nın kurulu olduğu diski seç.":
            "Sistem ve kullanıcı dosyaları doğrulandı. Bilgisayarı kapat, kurulum USB’sini veya ISO’yu çıkar ve Pruva diskinden başlat.");
    }else paragraph(x,y+188,w,R16,th.bad,25,job.error?job.error:"Disk kurulum için uygun değil.");
}
static void choose_materials(int x,int y,int width){
    const char *styles[]={"Renkli","Siyah","Beyaz","Şeffaf"};
    const char *finishes[]={"Berrak","Buzlu","Opak"};
    char label[44];FMT(label,"Simgeler  ·  %s",styles[clamp(profile.icon_style,0,3)]);
    text(x,y,B13,WHITE,label);
    endtext(x+width,y,M12,0xcde3f4,"F6");
    int gap=(width-4*32)/3;
    for(int i=0;i<4;i++){
        Rect area=box(x+i*(32+gap),y+17,32,32);
        icon_style(I_FILES,area.x,area.y,32,i);
        if(i==profile.icon_style)border(inset(area,-4),13,WHITE,236);
        else if(is_hot(ICON_STYLE,i))border(inset(area,-3),11,WHITE,135);
        tip(inset(area,-5),ICON_STYLE,i,styles[i]);
    }
    Rect mode=box(x-4,y+63,width+8,34);
    rounded(mode,17,WHITE,is_hot(GLASS_LEVEL,0)?51:21);
    border(mode,17,WHITE,63);
    FMT(label,"Cam  ·  %s",finishes[clamp(profile.glass,0,2)]);
    text(mode.x+13,cy(mode),M13,WHITE,label);
    endtext(right(mode)-13,cy(mode),M12,0xcde3f4,"F7");
    hit(mode,GLASS_LEVEL,0);
}
void setup_draw(void){
    owner=OWNER_SETUP;
    int w=min(880,sw-44),h=min(554,sh-28);
    Rect p=box((sw-w)/2,(sh-h)/2,w,h);
    int x=p.x,y=p.y,side=w>=840?264:216;
    shadow(p,30,40,80);frosted(p,30,th.dark?0x0b1c30:0x113448,th.dark?133:126);
    Rect prev=clip;clip=intersect(p,box(x+side,y,w-side,h));
    rounded(p,30,th.panel,glass_finish==GLASS_SOLID?255:th.dark?207:239);clip=prev;
    border(p,30,WHITE,73);
    fill(box(x+side,y,1,h),WHITE,64);
    symbol(I_HOME,x+26,y+34,43,WHITE);text(x+78,y+55,B22,WHITE,"Pruva");
    const char *labels[]={"Disk seçimi","Kişiselleştirme","Son kontrol","Kurulum"};
    for(int i=0;i<4;i++){
        int py=y+152+57*i;
        bool done=i<step&&step!=FAILED,here=i==min(step,3);
        if(i<3)fill(box(x+44,py+17,2,24),WHITE,done?151:65);
        circle(x+45,py,15,WHITE,here?245:done?59:21);
        border(box(x+30,py-15,30,30),15,WHITE,here?250:60);
        if(done)symbol(S_CHECK,x+36,py-9,18,WHITE);
        else{char n[4];FMT(n,"%d",i+1);center(x+45,py,B13,here?0x0b2d42:WHITE,n);}
        text(x+74,py,here?B15:M15,here?WHITE:0xd5e8f5,labels[i]);
    }
    if(step==PERSON&&!sec_panel)choose_materials(x+28,bottom(p)-166,side-56);
    text(x+29,bottom(p)-40,M13,0xcde3f4,boot->efi?"UEFI   ·   64 bit":"BIOS   ·   64 bit");
    Rect r=box(x+side+34,y+60,w-side-68,h-115);
    if(step<WORK)tool(box(right(p)-53,y+17,34,34),EXIT_BTN,0,S_CLOSE,"Kurulumdan çık",false);
    if(step==DISKS)selection(r);
    if(step==PERSON)person(r);
    if(step==CONFIRM)confirm(r);
    if(step>=WORK)progress(r);
    int by=bottom(p)-76;
    if(*error)trunc_text(r.x,by-19,r.w,M13,th.bad,error);
    if(step<=CONFIRM){
        btn(box(r.x,by,108,42),BACK,0,"Geri",S_LEFT,false,false);
        if(step==DISKS)tool(box(r.x+123,by+3,36,36),RESCAN,0,S_REFRESH,"Yeniden kontrol et",false);
        if(step==PERSON&&sec_panel){
            if(!deriving)btn(box(right(r)-156,by,156,42),NEXT,0,"Parolayı ekle",S_LOCK,true,false);
            return;
        }
        bool disabled=(step==DISKS&&selected<0)||(step==PERSON&&!valid_name(profile.name))||(step==CONFIRM&&!accepted);
        int bw=step==CONFIRM?190:133;
        btn(box(right(r)-bw,by,bw,42),NEXT,0,step==CONFIRM?"Kurulumu başlat":"Devam",step==CONFIRM?S_DOWNLOAD:S_RIGHT,true,disabled);
    }else if(step==WORK&&job.phase==INST_SCAN)btn(box(r.x,by,116,42),ABORT,0,"İptal",S_CLOSE,false,false);
    else if(step==FINISH){
        btn(box(r.x,by,162,42),REBOOT,0,"Yeniden başlat",S_RESTART,false,false);
        btn(box(right(r)-138,by,138,42),HALT,0,"Kapat",S_POWER,true,false);
    }else if(step==FAILED)btn(box(r.x,by,122,42),ABORT,0,"Geri",S_LEFT,false,false);
}
static void update(int a,int p){
    dirty=true;error[0]=0;
    if(step==PERSON&&sec_panel){
        if(a==EXIT_BTN){leave();return;}
        if(a==BACK){reset_fields();sec_panel=false;focus=0;return;}
        if(deriving)return;
        if(a==SECRET){focus=p==1;return;}
        if(a!=NEXT)return;
        if(phrase[0].length<PASS_MIN){COPY(error,"Parola en az 12 karakter olmalı.");focus=0;return;}
        if(!secure_equal(phrase[0].value,phrase[1].value,PASS_CAP)){
            COPY(error,"Parolalar eşleşmiyor.");secure_erase(phrase+1,sizeof *phrase);focus=1;return;
        }
        if(!derive_begin(phrase[0].value,NULL)){
            COPY(error,"İşlemcinin güvenli rastgele sayı kaynağı yok.");return;
        }
        deriving=true;progress_value=0;secure_erase(phrase,sizeof phrase);
        return;
    }
    if(step==PERSON&&a==SECURITY){
        if(encrypted){reset_encryption();focus=0;return;}
        u8 probe[16];
        if(!hardware_entropy(probe,sizeof probe)){
            COPY(error,"Şifreleme için işlemcide RDRAND desteği gerekli.");return;
        }
        reset_fields();sec_panel=true;focus=0;return;
    }
    if(a==BACK){
        if(step==PERSON)reset_encryption();
        if(!step){leave();return;}
        step--;focus=0;accepted=false;layout_us=step==PERSON?profile.us:prefs.us;return;
    }
    if(a==EXIT_BTN){layout_us=prefs.us;leave();return;}
    if(a==ABORT){reset_encryption();install_cancel();layout_us=prefs.us;scan();step=0;accepted=false;return;}
    if(a==RESCAN){scan();return;}
    if(a==HALT||a==REBOOT){request_power(a==REBOOT);return;}
    if(a==SCROLL){first=clamp(first+p,0,max(0,drive_count-3));return;}
    if(a==CHOOSE&&p>=0&&p<drive_count&&available[p]){
        selected=p;if(p<first)first=p;if(p>=first+3)first=p-2;return;
    }
    if(a==NAME){focus=0;select_name=false;return;}
    if(a==KBD){if(encrypted&&profile.us!=p){COPY(error,"Klavyeyi değiştirmek için önce parolayı kaldır.");return;}profile.us=p;layout_us=p;focus=1;return;}
    if(a==LOOK){profile.dark=p;theme_set(profile.dark,profile.accent);focus=2;return;}
    if(step==PERSON&&(a==ICON_STYLE||a==GLASS_LEVEL)){
        if(a==ICON_STYLE)profile.icon_style=clamp(p,0,3);
        else glass_finish=profile.glass=(profile.glass+1)%3;
        logf_("SETUP appearance icons=%u glass=%u\n",profile.icon_style,profile.glass);
        return;
    }
    if(step==CONFIRM&&a==PROFILES){
        unsigned limit=plan_limit(disk_plan(drives+selected));
        u8 random[8];
        if(limit<=1)return;
        if(!hardware_entropy(random,sizeof random)){
            COPY(error,"Ek profiller için RDRAND desteği gerekli.");return;
        }
        profile_slots=profile_slots%limit+1;accepted=false;
        logf_("SETUP profile slots=%u\n",profile_slots);return;
    }
    if(a==ACCEPT){accepted=!accepted;return;}
    if(a!=NEXT)return;
    if(step==DISKS&&selected>=0&&available[selected]){
        step=PERSON;layout_us=profile.us;focus=0;select_name=true;profile_slots=1;
    }else if(step==PERSON){
        if(!valid_name(profile.name)){COPY(error,"Geçerli bir ad gir.");return;}
        step=CONFIRM;accepted=false;
    }else if(step==CONFIRM&&accepted){
        if(!install_profiles(selected,profile,true,encrypted?&key:NULL,profile_slots)){COPY(error,"Disk kullanılamıyor. Disk seçimine dön.");accepted=false;return;}
        reset_encryption();step=WORK;last_drawn=-1;
    }
    logf_("SETUP step=%d\n",step);
}
void setup_input(Event e,Hit h){
    if(e.type==EV_RELEASE&&e.button==1&&h.owner==OWNER_SETUP){
        if(step==WORK&&h.action!=ABORT)return;
        if(step==WORK&&job.phase!=INST_SCAN)return;
        update(h.action,h.index);return;
    }
    if(e.type==EV_SCROLL&&step==DISKS){update(SCROLL,e.scroll>0?1:-1);return;}
    if(e.type!=EV_KEY)return;
    if(step==WORK){if(e.key==KEY_ESC&&job.phase==INST_SCAN)update(ABORT,0);return;}
    if(step==FINISH){if(e.key==KEY_ENTER)update(HALT,0);if(e.key==KEY_R)update(REBOOT,0);return;}
    if(step==FAILED){if(e.key==KEY_ENTER||e.key==KEY_ESC)update(ABORT,0);return;}
    if(e.key==KEY_ESC){update(BACK,0);return;}
    if(step==PERSON&&sec_panel){
        if(deriving)return;
        dirty=true;
        if(e.key==KEY_TAB){focus=1-focus;return;}
        if(e.key==KEY_ENTER){
            if(!focus&&!phrase[1].length)focus=1;
            else update(NEXT,0);
            return;
        }
        if(secret_input(phrase+focus,e))error[0]=0;
        return;
    }
    if(step==CONFIRM&&e.key==KEY_F4&&!e.mods){update(PROFILES,0);return;}
    if(step==PERSON&&e.key==KEY_F6){update(ICON_STYLE,(profile.icon_style+1)%4);return;}
    if(step==PERSON&&e.key==KEY_F7){update(GLASS_LEVEL,0);return;}
    if(step==PERSON&&(e.key==KEY_F5||(focus==3&&(e.key==KEY_SPACE||e.key==KEY_ENTER)))){
        update(SECURITY,0);return;
    }
    if(e.key==KEY_ENTER){update(NEXT,0);return;}
    if(step==DISKS){
        if(e.key==KEY_UP||e.key==KEY_DOWN||e.key==KEY_TAB){
            for(int i=1;i<=drive_count;i++){
                int idx=((selected<0?(e.key==KEY_UP?0:-1):selected)+(e.key==KEY_UP?-i:i)+drive_count)%drive_count;
                if(available[idx]){update(CHOOSE,idx);break;}
            }
        }
        if(e.key>=KEY_1&&e.key<=KEY_9)update(CHOOSE,e.key-KEY_1);
    }else if(step==PERSON){
        if(e.key==KEY_TAB){focus=(focus+(e.mods&MOD_SHIFT?3:1))%4;dirty=true;return;}
        if(focus>0&&focus<3&&(e.key==KEY_LEFT||e.key==KEY_RIGHT||e.key==KEY_SPACE)){
            update(focus==1?KBD:LOOK,focus==1?!profile.us:!profile.dark);return;
        }
        if(focus)return;
        char *s=profile.name;int n=strlen(s);
        if(e.key==KEY_A&&(e.mods&MOD_CTRL))select_name=true;
        else if(e.key==KEY_BACKSPACE){
            if(select_name)s[0]=0;
            else if(n)s[prev_char(s,n)]=0;
            select_name=false;
        }else if(e.ch>=32&&e.ch!=92&&e.ch!='/'&&!(e.mods&(MOD_ALT|MOD_CTRL|MOD_META))){
            if(select_name)s[0]=0;
            select_name=false;
            char tmp[6]={0};utf8_write(tmp,e.ch);
            if(tw(M16,s)<220&&strlen(s)+strlen(tmp)<sizeof profile.name)CAT(profile.name,tmp);
        }
        error[0]=0;dirty=true;
    }else if(step==CONFIRM&&e.key==KEY_SPACE)update(ACCEPT,0);
}
void setup_tick(void){
    if(step==PERSON&&sec_panel&&deriving){
        if(derive_step()){
            encrypted=derive_finish(&key);
            reset_fields();sec_panel=false;dirty=true;focus=0;
            logf_("SETUP encryption selected=%d\n",encrypted);
        }else if(derive_progress()-progress_value>=4){progress_value=derive_progress();dirty=true;}
        return;
    }
    if(step!=WORK)return;
    install_step();
    if(job.phase==INST_DONE)step=FINISH;
    if(job.phase==INST_ERROR)step=FAILED;
    int next=job.phase*101+job.percent;
    if(last_drawn!=next){last_drawn=next;dirty=true;}
}
