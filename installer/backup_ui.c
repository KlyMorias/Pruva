/* This is an exclusive screen, so applications cannot mutate the working
 * tree while a consistent snapshot is being read, verified or restored. */
#include "apps.h"
#include "backup.h"
#include "lock.h"
#include "removable.h"

enum Section { HOME, PICKER, PHRASE, WORK };
enum { BACK=1, FORWARD, OPTION, LIST, FIELD, ACCEPT, RESCAN, DEVICE, UP };
enum { ROWS=5 };
static enum Section section;
static bool restoring,approved;
static Secret pass[2];
static int focus;
static const char *warning;
static u64 last_redraw;
static Fat devices[USB_DISKS+1];
static FatItem files[FAT_LIST_MAX];
static int selected,scroll,source,count,device_count,depth;
static bool partial;
static u32 epoch;
static FatItem path[17];
static char directory[17][FS_NAME];

static void clear_input(void){
    secure_erase(pass,sizeof pass);
    focus=0;approved=false;warning=NULL;
}
static void home(void){
    clear_input();backup_cancel();section=HOME;restoring=false;dirty=true;
}
void backup_screen(void){
    if(ui_mode!=MODE_DESKTOP||!volume||fs_locked)return;
    if(transfer_busy()){toast(S_INFO,"Aktarım bitince Yedek’i açabilirsin.");return;}
    if(!recorder_finish()||!flush_editors()||!fs_save()||fs_failed){
        toast(S_WARNING,"Önce açık belgeleri diske kaydet.");return;
    }
    video_pause();music_stop();
    ui_mode=MODE_BACKUP;home();last_redraw=now;
    logf_("Backup: open\n");
}
static void load_folder(void){
    count=scroll=selected=0;warning=NULL;partial=false;dirty=true;
    if(!device_count){warning="Okunabilir FAT16, FAT32 veya exFAT bölümü bulunamadı.";return;}
    int total=fat_list(devices+source,depth?path+depth:NULL,files,FAT_LIST_MAX,&partial);
    if(total<0){warning="Klasör okunamadı. Aygıtı yenile.";return;}
    for(int i=0;i<total;i++)if(files[i].directory||name_suffix(files[i].name,".pvb"))
        files[count++]=files[i];
    logf_("Backup: media=%d folders and backups=%d depth=%d\n",source,count,depth);
}
static void choose_source(int which){
    source=device_count?(which+device_count)%device_count:0;
    depth=0;load_folder();
}
static void scan(void){
    clear_input();section=PICKER;device_count=0;
    removable_probe();
    for(int i=0;i<removable_count;i++)if(fat_find(devices+device_count,removable+i))device_count++;
    if(volume&&disk_existing(volume,payload->uuid)&&
       fat_mount(devices+device_count,volume,disk_plan(volume).share,disk_plan(volume).length))device_count++;
    epoch=usb_media_epoch;
    choose_source(0);
}
static bool active(void){
    return backup.phase==BK_DERIVE||backup.phase==BK_EXPORT||backup.phase==BK_VERIFY||backup.phase==BK_IMPORT;
}
bool backup_idle(void){
    if(active()||backup.phase==BK_RESTORED)return false;
    home();return true;
}
static void begin(void){
    if(pass[0].length<PASS_MIN){warning="En az 12 karakter gir.";focus=0;return;}
    if(!restoring&&!secure_equal(pass[0].value,pass[1].value,PASS_CAP)){
        warning="İki parola eşleşmiyor.";secure_erase(pass+1,sizeof *pass);focus=1;return;
    }
    if(!restoring)backup_export(pass[0].value);
    else if(selected>=0&&selected<count&&epoch==usb_media_epoch)backup_open(devices+source,files+selected,pass[0].value);
    else{scan();return;}
    clear_input();section=WORK;
}
static void choose_item(void){
    if(!count)return;
    const FatItem *item=files+selected;
    if(item->directory){
        if(depth>=16){warning="En fazla 16 klasör düzeyi açılabilir.";return;}
        depth++;path[depth]=*item;COPY(directory[depth],item->name);load_folder();return;
    }
    clear_input();section=PHRASE;
}
static void go_back(void){
    if(section==HOME){home();ui_mode=MODE_DESKTOP;return;}
    if(section==WORK&&backup.phase==BK_RESTORED)return;
    if(section==PHRASE&&restoring){clear_input();section=PICKER;return;}
    if(section==PICKER&&depth){depth--;load_folder();return;}
    home();
}
void backup_tick(void){
    if(restoring&&epoch!=usb_media_epoch&&
       (section==PICKER||section==PHRASE||(section==WORK&&(active()||backup.phase==BK_READY)))){
        backup_cancel();scan();warning="Aygıt listesi değişti. Yedeği yeniden seç.";return;
    }
    if(section!=WORK||!active())return;
    enum BackupPhase before=backup.phase;
    backup_step();
    if(backup.phase!=before||now-last_redraw>=85){dirty=true;last_redraw=now;}
}
static void select_row(int row){
    selected=clamp(row,0,max(0,count-1));
    scroll=clamp(scroll,max(0,selected-ROWS+1),selected);
}
void backup_input(Event e,Hit h){
    int a=0,index=0;
    if(e.type==EV_RELEASE&&e.button==1&&h.owner==OWNER_SETUP){a=h.action;index=h.index;}
    if(e.type==EV_SCROLL&&section==PICKER){select_row(selected-e.scroll);dirty=true;return;}
    if(e.type==EV_KEY){
        if(e.key==KEY_ESC)a=BACK;
        else if(e.key==KEY_ENTER||e.key==KEY_KP_ENTER)a=FORWARD;
        else if(section==PHRASE){
            if(e.key==KEY_TAB&&!restoring){focus^=1;dirty=true;}
            else if(secret_input(pass+focus,e))warning=NULL;
            return;
        }else if(section==HOME){
            if(e.key==KEY_1||e.key==KEY_2){a=OPTION;index=e.key-KEY_1;}
            if(e.key==KEY_TAB||e.key==KEY_UP||e.key==KEY_DOWN){restoring=!restoring;dirty=true;}
        }else if(section==PICKER){
            if(e.key==KEY_F5)a=RESCAN;
            if(e.key==KEY_BACKSPACE)a=UP;
            if(e.key==KEY_TAB||e.key==KEY_RIGHT||e.key==KEY_LEFT){a=DEVICE;index=e.key==KEY_LEFT?-1:1;}
            if(e.key==KEY_DOWN)select_row(selected+1);
            if(e.key==KEY_UP)select_row(selected-1);
            if(e.key==KEY_HOME)select_row(0);
            if(e.key==KEY_END)select_row(count-1);
            if(e.key==KEY_PGDN)select_row(selected+ROWS);
            if(e.key==KEY_PGUP)select_row(selected-ROWS);
            dirty=true;
        }else if(e.key==KEY_SPACE)a=ACCEPT;
    }
    if(!a)return;
    dirty=true;
    if(a==BACK){go_back();return;}
    if(section==HOME){
        if(a==OPTION)restoring=!!index;
        if(a==OPTION||a==FORWARD){
            if(restoring)scan();else{section=PHRASE;clear_input();}
        }
    }else if(section==PICKER){
        if(a==RESCAN)scan();
        if(a==DEVICE)choose_source(source+index);
        if(a==UP&&depth){depth--;load_folder();}
        if(a==LIST&&index>=0&&index<count){select_row(index);choose_item();}
        if(a==FORWARD)choose_item();
    }else if(section==PHRASE){
        if(a==FIELD)focus=index&& !restoring;
        if(a==FORWARD){
            if(!restoring&&!focus&&!pass[1].length)focus=1;
            else begin();
        }
    }else if(section==WORK){
        if(backup.phase==BK_READY){
            if(a==ACCEPT)approved=!approved;
            if(a==FORWARD&&approved)backup_restore(true);
        }else if(a==FORWARD&&!active()){
            if(backup.phase==BK_RESTORED)reboot();
            if(backup.phase==BK_ERROR&&restoring&&epoch==usb_media_epoch){
                backup_cancel();clear_input();section=PICKER;
            }else if(backup.phase==BK_SAVED){home();ui_mode=MODE_DESKTOP;}
            else home();
        }
    }
}
static void option(Rect r,int index,int icon,const char *label,const char *info){
    bool selected=restoring==!!index;
    rounded(r,19,is_hot(OPTION,index)?th.hover:th.card,222);
    border(r,19,selected?th.accent:th.line,selected?201:166);
    int x=r.x+20,y=cy(r);
    app_icon(icon,x,y-23,46);
    text(x+66,y-14,B18,th.ink,label);
    text(x+66,y+15,M14,th.subtle,info);
    char key[4];FMT(key,"%d",index+1);
    endtext(right(r)-54,y,M14,th.faint,key);
    symbol(S_RIGHT,right(r)-39,y-10,20,th.subtle);
    hit(r,OPTION,index);
}
static void menu(Rect r){
    int x=r.x,y=r.y,w=r.w;
    option(box(x,y,w,93),0,I_ARCHIVE,"Yedek oluştur","Dosyalar, takvim, ayarlar ve uygulama kayıtları");
    option(box(x,y+106,w,93),1,I_TRANSFER,"Geri yükle","USB bellekten veya PRUVAPAY bölümünden aç");
    symbol(S_INFO,x+2,y+233,19,th.subtle);
    paragraph(x+32,y+231,w-45,R15,th.subtle,23,
      "Yedek, sistem diskinin PRUVAPAY bölümüne kaydedilir. Disk arızasından korunmak için .pvb dosyasını başka bir diske de kopyala.");
}
static void picker(Rect r){
    int x=r.x,y=r.y,w=r.w;
    card(box(x,y,w,45),14);
    if(depth)tool(box(x+7,y+5,35,35),UP,0,S_UP,"Üst klasör",false);
    int left=x+(depth?50:18);
    if(device_count){
        Fat *v=devices+source;
        char caption[130];
        FMT(caption,"%s   /   %s",v->disk==volume?"PRUVAPAY":v->label[0]?v->label:"USB",depth?directory[depth]:"Ana klasör");
        trunc_text(left,y+23,w-200,B14,th.ink,caption);
    }
    if(device_count>1){
        tool(box(right(r)-121,y+5,35,35),DEVICE,-1,S_LEFT,"Önceki aygıt",false);
        tool(box(right(r)-82,y+5,35,35),DEVICE,1,S_RIGHT,"Sonraki aygıt   ·   Tab",false);
    }
    tool(box(right(r)-43,y+5,35,35),RESCAN,0,S_REFRESH,"Yenile   ·   F5",false);
    if(!count){
        symbol(S_ARCHIVE,cx(r)-19,y+111,38,th.faint);
        center(cx(r),y+183,B16,th.ink,"Bu konumda yedek yok");
        center(cx(r),y+213,M14,th.subtle,"FAT16, FAT32 veya exFAT aygıtını takıp F5 ile yenileyebilirsin.");
    }
    for(int i=scroll;i<min(count,scroll+ROWS);i++){
        Rect line=box(x,y+55+(i-scroll)*47,w,44);
        if(i==selected||is_hot(LIST,i))rounded(line,12,i==selected?th.selected:th.hover,255);
        const FatItem *f=files+i;
        app_icon(f->directory?I_FILES:I_ARCHIVE,x+12,cy(line)-15,30);
        trunc_text(x+56,cy(line),w-206,B14,th.ink,f->name);
        char size[32];fs_size(size,sizeof size,f->bytes);
        endtext(right(r)-21,cy(line),M13,th.subtle,f->directory?"Klasör":size);
        hit(line,LIST,i);
    }
    if(warning)text(x+5,y+313,M14,th.bad,warning);
    else{
        text(x+5,y+313,M13,th.subtle,partial?"Liste sınırına ulaşıldı.":"Yalnızca klasörler ve .pvb dosyaları gösterilir.");
        if(count){char index[24];FMT(index,"%d / %d",selected+1,count);endtext(right(r)-4,y+313,M13,th.subtle,index);}
    }
}
static void phrase_view(Rect r){
    int x=r.x,y=r.y,w=r.w;
    if(restoring){
        app_icon(I_ARCHIVE,x,y+10,44);
        trunc_text(x+60,y+31,w-68,B16,th.ink,files[selected].name);
    }else{
        text(x,y+18,B17,th.ink,"Yedek için ayrı bir parola belirle");
        text(x,y+44,M14,th.subtle,"En az 12 karakter kullan. Bu parola olmadan yedeği geri yükleyemezsin.");
    }
    text(x+2,y+90,B14,th.ink,"Yedek parolası");
    endtext(right(r)-2,y+90,M13,th.subtle,layout_us?"EN  ·  US":"TR  ·  Q");
    secret_field(box(x,y+108,w,48),FIELD,0,pass,!focus,false);
    if(restoring){
        paragraph(x,y+195,w-12,R15,th.subtle,23,
          "Dosyanın tamamı kontrol edilir. İçeriği doğruladıktan sonra geri yüklemeyi ayrıca onaylayabilirsin.");
    }else{
        text(x+2,y+195,B14,th.ink,"Parolayı tekrarla");
        secret_field(box(x,y+213,w,48),FIELD,1,pass+1,focus,false);
    }
    if(warning)text(x+2,y+300,M14,th.bad,warning);
    else if(!restoring)text(x+2,y+300,M14,th.subtle,"Çöp Kutusu dahildir. Sistem dosyaları ve giriş parolası yedeklenmez.");
}
static void progress(Rect r){
    int x=r.x,y=r.y,w=r.w;
    bool waiting=backup.phase==BK_DERIVE;
    const char *title=waiting?"Parola işleniyor":backup.phase==BK_EXPORT?"Şifreli yedek oluşturuluyor":
        backup.phase==BK_VERIFY?"Yedeğin tamamı doğrulanıyor":"Profil geri yükleniyor";
    symbol(waiting?S_LOCK:S_DISK,cx(r)-21,y+34,42,th.accent);
    center(cx(r),y+116,B20,th.ink,title);
    rounded(box(x+48,y+161,w-96,8),4,th.line,255);
    rounded(box(x+48,y+161,max(8,(int)(w-96)*backup.percent/100),8),4,th.accent,255);
    char status[48];FMT(status,"%%%u",backup.percent);
    center(cx(r),y+203,B16,th.ink,status);
    center(cx(r),y+254,M14,th.subtle,backup.phase==BK_VERIFY?"Bu sırada diske yazılmaz.":
        waiting?"Bu işlem biraz sürebilir.":"Tamamlanana kadar bilgisayarı kapatma.");
}
static bool compatible(void){
    return !backup.encrypted||fs_encrypted;
}
static void summary(Rect r){
    int x=r.x,y=r.y,w=r.w;
    if(backup.phase==BK_ERROR){
        symbol(S_WARNING,cx(r)-22,y+33,44,th.bad);
        center(cx(r),y+119,B20,th.ink,"İşlem tamamlanamadı");
        paragraph(x+63,y+169,w-126,R15,th.subtle,23,backup.error);
        return;
    }
    bool ready=backup.phase==BK_READY;
    char line[110],size[28];fs_size(size,sizeof size,backup.bytes);
    card(box(x,y,w,100),18);
    app_icon(I_ARCHIVE,x+19,y+26,48);
    trunc_text(x+86,y+34,w-153,B16,th.ink,backup.name);
    Date d=backup.created;
    FMT(line,"%02d.%02d.%04d   ·   %02d.%02d   ·   %s   ·   Şifreli yedek",d.day,d.month,d.year,d.hour,d.minute,size);
    trunc_text(x+86,y+65,w-153,M14,th.subtle,line);
    symbol(S_CHECK,right(r)-49,y+38,24,th.good);
    FMT(line,"%u dosya    ·    %u klasör    ·    %u takvim kaydı",backup.files,backup.folders,backup.events);
    text(x+4,y+130,B15,th.ink,line);
    if(ready){
        if(!compatible()){
            paragraph(x+4,y+178,w-18,R15,th.bad,22,
                "Bu yedek şifreli bir profilden alındı. Dosyaları yalnızca şifreli bir Pruva kurulumuna geri yükleyebilirsin.");
            return;
        }
        paragraph(x+4,y+168,w-18,R15,th.ink,23,fs_encrypted?
            "Mevcut profil ve dosyalar yedekle değiştirilecek. Bu bilgisayarın giriş parolası, klavyesi ve ağ ayarları korunacak.":
            "Mevcut profil ve dosyalar yedekle değiştirilecek. Bu kurulum parolasız olduğundan geri yüklenen dosyalar diskte şifrelenmeyecek.");
        Rect action=box(x+4,y+257,w-8,42);
        rounded(box(action.x,cy(action)-11,22,22),6,approved?th.accent:th.card,255);
        border(box(action.x,cy(action)-11,22,22),6,approved?th.accent:th.faint,255);
        if(approved)symbol(S_CHECK,action.x+3,cy(action)-8,16,th.on_accent);
        text(x+40,cy(action),B14,th.ink,"Mevcut profilin değiştirilmesini onaylıyorum.");
        endtext(right(action),cy(action),M13,th.subtle,"Boşluk");hit(action,ACCEPT,0);
    }else{
        bool restored=backup.phase==BK_RESTORED;
        text(x+4,y+187,B17,th.good,restored?"Profil geri yüklendi":"PRUVAPAY bölümüne kaydedildi");
        paragraph(x+4,y+224,w-18,R15,th.subtle,23,restored?
          "Geri yüklenen dosyaları ve ayarları kullanmaya başlamak için bilgisayarı yeniden başlat.":
          "Dosyayı başka bir diske de kopyala. Parolayı güvenli bir yerde sakla. Yedeği açmak için bu ekrandan Geri yükle’yi seç.");
    }
}
void backup_draw(void){
    owner=OWNER_SETUP;
    Rect p=box(sw/2-358,sh/2-266,716,532);
    panel(p,30,true);
    int x=p.x+38,y=p.y+34,w=p.w-76,by=bottom(p)-76;
    int edge=x+w;
    const char *title=section==HOME?"Yedekleme":section==PICKER?"Yedeği seç":
        section==PHRASE?restoring?"Yedeğin kilidini aç":"Şifreli yedek":backup.phase==BK_READY?"Yedek doğrulandı":
        restoring?"Geri yükleme":"Yedekleme";
    app_icon(I_DISK,x-2,y-3,53);
    text(x+66,y+12,B24,th.ink,title);
    char hint[128];
    FMT(hint,"PruvaFS    ·    %s    ·    %s",fs_encrypted?"Şifreli profil":"Parolasız profil",volume->model);
    trunc_text(x+66,y+42,w-76,M13,th.subtle,hint);
    Rect body=box(x,y+82,w,330);
    if(section==HOME)menu(body);
    else if(section==PICKER)picker(body);
    else if(section==PHRASE)phrase_view(body);
    else if(active())progress(body);
    else summary(body);
    if(backup.phase!=BK_RESTORED)btn(box(x,by,126,43),BACK,0,active()?"İptal":"Geri",S_LEFT,false,false);
    if(section==HOME)btn(box(edge-167,by,167,43),FORWARD,0,"Devam et",S_RIGHT,true,false);
    else if(section==PICKER)btn(box(edge-155,by,155,43),FORWARD,0,"Aç",S_RIGHT,true,!count);
    else if(section==PHRASE)
        btn(box(edge-181,by,181,43),FORWARD,0,restoring?"Doğrula":"Yedekle",S_LOCK,true,false);
    else if(backup.phase==BK_READY)
        btn(box(edge-183,by,183,43),FORWARD,0,"Geri yükle",S_RESTORE,true,!approved||!compatible());
    else if(backup.phase==BK_RESTORED)
        btn(box(edge-205,by,205,43),FORWARD,0,"Yeniden başlat",S_RESTART,true,false);
    else if(!active())btn(box(edge-173,by,173,43),FORWARD,0,backup.phase==BK_ERROR?"Geri dön":"Bitti",S_CHECK,true,false);
}
