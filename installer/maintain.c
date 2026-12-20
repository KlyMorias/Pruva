/* The maintenance screen is shared by the installed desktop and live
 * recovery media. Only a live boot exposes the update and rollback tools. */
#include "apps.h"
#include "service.h"
#include "exchange.h"

enum { EXIT=1,PREV,NEXT,RESCAN,ASK,ACCEPT,APPLY,POWER };
static int previous,available[MAX_DRIVES],total,selected;
static unsigned pending;
static bool accepted;
static u64 last;

static void scan(void){
    pending=0;accepted=false;
    if(total)service_scan(available[selected]);
    dirty=true;
}
static void list(void){
    total=selected=0;
    for(int i=0;i<drive_count;i++){
        if(payload->installed?(drives+i==volume):service_present(i))available[total++]=i;
    }
    scan();
}
void maintain_open(void){
    if(ui_mode!=MODE_WELCOME&&ui_mode!=MODE_DESKTOP)return;
    if(ui_mode==MODE_DESKTOP){
        if(transfer_busy()){toast(S_INFO,"Önce açık aktarımın bitmesini bekle.");return;}
        if(!volume||!recorder_finish()||!flush_editors()||!fs_save()){
            toast(S_WARNING,"Kurtarmayı açmadan önce dosyalarını kaydet.");return;
        }
        video_pause();music_stop();
    }
    if(!service_close())return;
    previous=ui_mode;ui_mode=MODE_SERVICE;pending=0;last=now;
    list();logf_("Recovery: %d installation(s)\n",total);dirty=true;
}
void maintain_tick(void){
    if(service.phase!=SRV_CHECK&&!service_writing())return;
    enum ServicePhase before=service.phase;
    service_step();
    if(before!=service.phase||now-last>=85){dirty=true;last=now;}
}
static void slot(Rect r,int i){
    bool tested=service.checked[i],ok=service.good[i];
    bool active=service.online&&!!boot->recovery==i;
    bool target=service_writing()&&tested&&!ok;
    card(r,18);
    Color c=target||!tested?th.subtle:ok?th.good:th.bad;
    int x=r.x+20,y=r.y;
    text(x,y+26,B16,th.ink,i?"Yedek sistem":"Ana sistem");
    if(active)endtext(right(r)-19,y+26,M13,th.subtle,"Kullanımda");
    char line[80];
    if(service.build[i])FMT(line,"PRUVA.%s   ·   %08X",i?"BAK":"SYS",service.build[i]);
    else FMT(line,"PRUVA.%s",i?"BAK":"SYS");
    text(x,y+54,M13,th.subtle,line);
    symbol(target||!tested?S_REFRESH:ok?S_CHECK:S_WARNING,x,y+76,18,c);
    text(x+25,y+85,B14,c,target?"Yenileniyor":!tested?"Denetleniyor":ok?"Doğrulandı":"Hasarlı");
}
static const char *button(unsigned a){
    return a==REPAIR_COPY?"Onar":a==ROLL_BACK?"Geri dön":"Güncelle";
}
static const char *explain(unsigned a){
    if(a==REPAIR_COPY)return service.good[0]?
        "Hasarlı yedek, doğrulanan ana sistemden yeniden oluşturulacak. Kullanıcı dosyalarına dokunulmayacak.":
        "Hasarlı ana sistem, doğrulanan yedekten yeniden oluşturulacak. Kullanıcı dosyalarına dokunulmayacak.";
    if(a==ROLL_BACK)return "Ana sistem yedekteki sürümle değiştirilecek. Güncel sürümün üzerine yazılacak. Profil ve dosyalar korunacak.";
    return service.good[0]?
        "Mevcut sistem yedekte kalacak. Ana sistem bu kurulum ortamındaki sürümle değiştirilecek. Yalnızca güvendiğin bir ortam kullan.":
        "Sağlam yedek korunacak. Ana sistem bu kurulum ortamındaki sürümle değiştirilecek. Yalnızca güvendiğin bir ortam kullan.";
}
static void status(Rect r){
    int x=r.x,y=r.y,w=r.w;
    if(pending){
        paragraph(x,y+4,w,R15,th.ink,22,explain(pending));
        Rect toggle=box(x,y+63,w,38);
        rounded(box(x,cy(toggle)-10,21,21),6,accepted?th.accent:th.card,255);
        border(box(x,cy(toggle)-10,21,21),6,accepted?th.accent:th.faint,255);
        if(accepted)symbol(S_CHECK,x+2,cy(toggle)-8,17,WHITE);
        text(x+32,cy(toggle),B14,th.ink,"Seçili diskte bu işlemi onaylıyorum.");
        endtext(right(r),cy(toggle),M13,th.subtle,"Boşluk");
        hit(toggle,ACCEPT,0);
    }else if(service_writing()||service.phase==SRV_CHECK){
        bool check=service.phase==SRV_CHECK;
        text(x,y+9,B16,th.ink,check?"İki kopya denetleniyor":service.phase==SRV_WRITE?
            "Sistem dosyası yazılıyor":"Diskten geri okunuyor");
        char percent[16];FMT(percent,"%%%d",service.percent);
        endtext(right(r),y+9,B15,th.ink,percent);
        rounded(box(x,y+35,w,8),4,th.line,255);
        rounded(box(x,y+35,max(8,w*service.percent/100),8),4,th.accent,255);
        text(x,y+71,M14,th.subtle,check?"Denetim sırasında diske yazılmaz.":"İşlem bitene kadar bilgisayarı kapatma.");
    }else{
        const char *title,*caption;
        Color c=th.ink;
        if(service.phase==SRV_ERROR){title="İşlem durdu";caption=service.error;c=th.bad;}
        else if(service.phase==SRV_DONE){
            title=service.operation==REPAIR_COPY?"Onarım tamamlandı":service.operation==ROLL_BACK?"Önceki sürüm geri yüklendi":"Güncelleme tamamlandı";
            caption=service.online?"Ana sistem ve yedek doğrulandı. Bir sonraki açılışta ana sistem kullanılacak.":
                "İki kopya doğrulandı. Bilgisayarı kapatıp kurulum ortamını çıkar. Sonra sistem diskinden başlat.";
        }else if(service.actions&REPAIR_COPY){
            title="Bir kopya hasarlı";
            caption=explain(REPAIR_COPY);
        }else{
            title=service.same?"Her iki kopya da sağlam":"İki farklı sürüm doğrulandı";
            if(!service.online&&!service.loader_match)
                caption="Bu ortamın açılış dosyaları veya lisans metni farklı. Güncelleme için uyumlu bir ortam gerekli.";
            else if(service.actions&INSTALL_UPDATE)
                caption="Bu kurulum ortamında farklı bir sürüm var. Güncelleme mevcut ana sistemi yedek olarak saklar.";
            else if(service.actions&ROLL_BACK)
                caption="Ana sistem kurulum ortamıyla aynı. Yedekteki sürümü geri yükleyebilirsin.";
            else if(service.online&&!service.same)caption="Önceki sürüme dönmek için kurulum ortamından başlatıp F8 tuşuna bas.";
            else caption="Sistem dosyalarının bütünlük denetimi tamamlandı. Onarım gerekmiyor.";
        }
        text(x,y+9,B18,c,title);paragraph(x,y+41,w,R15,th.subtle,22,caption);
    }
}
void maintain_draw(void){
    owner=OWNER_SETUP;
    Rect p=box(sw/2-354,sh/2-259,708,518);
    panel(p,29,true);
    int x=p.x+38,y=p.y+36,w=p.w-76,edge=x+w,by=bottom(p)-77;
    app_icon(I_DISK,x-3,y-3,52);
    text(x+64,y+11,B24,th.ink,"Sistem kurtarma");
    char info[105];
    FMT(info,"%s   ·   %s   ·   %08X",payload->installed?"Açık oturum":"Kurulum ortamı",RELEASE,payload->checksum);
    text(x+64,y+42,M13,th.subtle,info);
    if(!service_writing()&&!pending)
        tool(box(edge-35,y+7,35,35),RESCAN,0,S_REFRESH,"Yeniden denetle   ·   F5",false);
    if(!total){
        symbol(S_RESTORE,cx(p)-25,y+129,50,th.subtle);
        center(cx(p),y+218,B21,th.ink,"Uyumlu bir kurulum bulunamadı");
        center(cx(p),y+259,M15,th.subtle,"Bu araç iki sistem kopyası içeren Pruva diskleri için kullanılabilir.");
        center(cx(p),y+287,M14,th.subtle,"Disklere yazılmadı.");
    }else{
        Drive *d=drives+available[selected];
        char capacity[28];disk_capacity(capacity,sizeof capacity,d->sectors);
        FMT(info,"Disk %d   ·   %s   ·   %s   ·   %s",available[selected]+1,d->bus,d->model,capacity);
        trunc_text(x,y+93,w-115,B15,th.ink,info);
        FMT(info,"Seri numarası   %s",*d->serial?d->serial:"—");
        trunc_text(x,y+118,w-115,M13,th.subtle,info);
        if(total>1&&!pending&&!service_writing()){
            tool(box(edge-82,y+85,36,36),PREV,0,S_LEFT,"Önceki disk",false);
            tool(box(edge-38,y+85,36,36),NEXT,0,S_RIGHT,"Sonraki disk",false);
        }
        slot(box(x,y+146,(w-14)/2,110),0);
        slot(box(x+(w+14)/2,y+146,(w-14)/2,110),1);
        status(box(x,y+284,w,106));
    }
    if(service_writing())return;
    btn(box(x,by,117,43),EXIT,0,pending?"Vazgeç":"Geri",S_LEFT,false,false);
    if(pending)btn(box(edge-170,by,170,43),APPLY,0,button(pending),S_CHECK,true,!accepted);
    else if(service.phase==SRV_DONE||(!service.actions&&service.phase==SRV_READY)){
        if(previous==MODE_WELCOME)
            btn(box(edge-137,by,137,43),POWER,0,"Kapat",S_POWER,true,false);
        else btn(box(edge-180,by,180,43),EXIT,0,"Masaüstüne dön",S_MONITOR,true,false);
    }else{
        int pos=edge;
        if(service.actions&REPAIR_COPY){
            btn(box(pos-139,by,139,43),ASK,REPAIR_COPY,"Onar   R",S_RESTORE,true,false);pos-=151;
        }
        if(service.actions&INSTALL_UPDATE){
            btn(box(pos-162,by,162,43),ASK,INSTALL_UPDATE,"Güncelle   G",S_DOWNLOAD,true,false);pos-=174;
        }
        if(service.actions&ROLL_BACK)
            btn(box(pos-190,by,190,43),ASK,ROLL_BACK,"Geri yükle   Y",S_RESTORE,false,false);
    }
}
void maintain_input(Event e,Hit h){
    if(service_writing())return;
    int a=0;unsigned arg=0;
    if(e.type==EV_RELEASE&&e.button==1&&h.owner==OWNER_SETUP){a=h.action;arg=h.index;}
    if(e.type==EV_KEY){
        if(e.key==KEY_ESC)a=EXIT;
        if(e.key==KEY_F5)a=RESCAN;
        if(e.key==KEY_RIGHT)a=NEXT;
        if(e.key==KEY_LEFT)a=PREV;
        if(e.key==KEY_SPACE)a=ACCEPT;
        if(e.key==KEY_ENTER)a=pending?APPLY:service.phase==SRV_DONE?EXIT:0;
        if(e.key==KEY_R){a=ASK;arg=REPAIR_COPY;}
        if(e.key==KEY_G){a=ASK;arg=INSTALL_UPDATE;}
        if(e.key==KEY_Y){a=ASK;arg=ROLL_BACK;}
    }
    if(!a)return;
    dirty=true;
    if(pending){
        if(a==EXIT){pending=0;accepted=false;}
        if(a==ACCEPT)accepted=!accepted;
        if(a==APPLY&&accepted){service_start(pending,true);pending=0;accepted=false;}
        return;
    }
    if(a==EXIT){service_close();ui_mode=previous;return;}
    if(a==POWER){ask_power();return;}
    if(a==RESCAN){service_close();list();return;}
    if(total>1&&(a==NEXT||a==PREV)){
        selected=(selected+(a==NEXT?1:total-1))%total;scan();return;
    }
    if(a==ASK&&(service.actions&arg)){
        accepted=false;pending=arg;logf_("Recovery: confirming action=%u\n",arg);
    }
}
