#include "apps.h"
#include "exchange.h"
#include "removable.h"
enum {MODE=1,SOURCE,REFRESH,UP,ITEM,ACTION,VIEW,SCROLL,CANCEL,MARK,CLEAR,COPY_DIR};
static Fat media[USB_DISKS+1];
static FatItem list[FAT_LIST_MAX];
static int ids[FS_MAX],sources,source,depth,mode,count,current,offset_y,visible,last;
static FatItem path[17];
static u32 epoch;
static char folders[17][FS_NAME],status[132];
static u64 last_click;
static bool bad,limited,marked[FAT_LIST_MAX];
static int picked,anchor;
static void clear_picks(void){memset(marked,0,sizeof marked);picked=0;anchor=-1;}
static void mark(int index,bool range){
    if(mode||index<0||index>=count)return;
    if(range&&anchor>=0){
        for(int i=min(index,anchor);i<=max(index,anchor);i++)if(!marked[i]){marked[i]=true;picked++;}
    }else{
        marked[index]=!marked[index];picked+=marked[index]?1:-1;anchor=index;
    }
    last=-1;last_click=0;current=index;status[0]=0;
}

static void message(const char *text_,bool warn){
    COPY(status,text_);bad=warn;dirty=true;
}
static void refresh_local(void){
    count=0;
    for(int i=FS_FIRST;i<FS_MAX;i++){
        Node *f=node(i);
        if(f&&regular_file(f->type)&&!fs_child(FS_TRASH,i))ids[count++]=i;
    }
}
static void load_dir(void){
    clear_picks();count=current=offset_y=0;last=-1;last_click=0;limited=false;
    message("",false);
    if(mode){refresh_local();return;}
    if(!sources)return;
    count=fat_list(media+source,depth?path+depth:NULL,list,FAT_LIST_MAX,&limited);
    if(count<0){count=0;message("Klasör okunamadı. Diski yenile.",true);}
    if(media[source].bits==EXFAT)logf_("Exchange: exFAT source=%d entries=%d depth=%d\n",source,count,depth);
    else logf_("Exchange: FAT%u source=%d entries=%d depth=%d\n",media[source].bits,source,count,depth);
}
static void select_source(int i){
    source=sources?i%sources:0;depth=0;load_dir();
}
static void scan(void){
    removable_probe();
    sources=0;
    for(int i=0;i<removable_count;i++)if(fat_find(media+sources,removable+i))sources++;
    if(volume&&disk_existing(volume,payload->uuid)&&fat_mount(media+sources,volume,disk_plan(volume).share,disk_plan(volume).length))sources++;
    epoch=usb_media_epoch;
    select_source(0);
}
void transfer_begin(int arg){
    if(exchange_busy())return;
    mode=arg>=FS_FIRST;scan();
    if(mode)for(int i=0;i<count;i++)if(ids[i]==arg)current=i;
    offset_y=current;
}
static void result(const char *reason){
    if(reason){message(reason,true);return;}
    if(exchange_busy()){message("",false);return;}
    if(!node(last))return;
    if(folder(last))FMT(status,"Belgeler  /  %s",node(last)->name);
    else FMT(status,"%s klasörüne kopyalandı",node(node(last)->parent)->name);
    clear_picks();
    if(volume&&!fs_save()){message("Kopya bellekte kaldı. Disk kaydı başarısız.",true);return;}
    bad=false;dirty=true;
}
void transfer_close(void){exchange_cancel();}
void transfer_tick(void){
    if(exchange_busy()){
        if(exchange_outgoing()){
            int before=exchange_percent();
            char output[13];
            const char *reason=exchange_export_step(output);
            if(reason)message(reason,true);
            else if(output[0]){
                FMT(status,"PRUVAPAY  /  %s kaydedildi",exchange_last_name());bad=false;
                toast(S_CHECK,status);dirty=true;
            }else if(before!=(int)exchange_percent())dirty=true;
            return;
        }
        if(epoch!=usb_media_epoch){
            exchange_cancel();scan();message("USB bağlantısı değişti. Aktarım iptal edildi.",true);return;
        }
        int pct=exchange_percent();
        const char *entry=exchange_group_name();
        const char *reason=exchange_continue(&last);
        if(!exchange_busy())result(reason);
        else if(pct!=(int)exchange_percent()||entry!=exchange_group_name())dirty=true;
        return;
    }
    if(!mode&&epoch!=usb_media_epoch&&!modal_open)scan();
}
static bool export_file(int id,const char *unused){
    (void)unused;
    const char *reason=exchange_export_begin(id);
    if(reason){modal_error(reason);return false;}
    message("",false);
    return true;
}
static void activate(void){
    if(current<0||current>=count)return;
    if(mode){
        if(!volume){message("Dışa aktarmak için kurulu Pruva’yı aç.",true);return;}
        int id=ids[current];
        if(!node(id))return;
        confirm_action("Kopyayı paylaş","PRUVAPAY bölümünde dosya adını ve içeriğini diğer sistemler şifresiz okuyabilir.","Dışa aktar",id,export_file);
        return;
    }
    if(!sources||epoch!=usb_media_epoch){scan();return;}
    if(picked){
        last=-1;
        const char *reason=exchange_group(media+source,list,marked,count);
        if(reason)message(reason,true);
        else {message("",false);last_click=0;}
        return;
    }
    FatItem *item=list+current;
    if(item->directory){
        if(depth>=16){message("En çok 16 iç içe klasöre girilebilir.",true);return;}
        for(int i=0;i<=depth;i++)if(path[i].first==item->first){message("Klasör döngüsü bulundu.",true);return;}
        depth++;path[depth]=*item;COPY(folders[depth],item->name);load_dir();return;
    }
    const char *reason=exchange_begin(media+source,item,&last);
    result(reason);
}
static int picture_for(int type){
    return type==NODE_ICAL?I_CALENDAR:type==NODE_WORD?I_WRITER:type==NODE_BOOK?I_TABLE:type==NODE_PDF?I_PAPER:type==NODE_VIDEO?I_VIDEO:type==NODE_ARCHIVE?I_ARCHIVE:type==NODE_TABLE?I_TABLE:type==NODE_PROGRAM?I_STUDIO:type==NODE_AUDIO?I_PLAYER:type==NODE_SONG?I_MUSIC:type==NODE_PICTURE?I_PHOTOS:type==NODE_FOLDER?I_FOLDER:I_DOC;
}
static void row(Rect r,int i){
    FatItem *item=mode?NULL:list+i;
    Node *n=mode?node(ids[i]):NULL;
    bool dir=!mode&&item->directory;
    int kind=n?n->type:dir?NODE_FOLDER:exchange_kind(item->name);
    bool active=i==current||(!mode&&marked[i]);
    if(active||is_hot(ITEM,i))rounded(r,10,active?th.selected:th.hover,255);
    int mid=cy(r);
    int padding=mode?0:29;
    app_icon(picture_for(kind),r.x+9+padding,mid-16,32);
    trunc_text(r.x+51+padding,mid,r.w-303-padding,active?B14:M14,kind?th.ink:th.faint,n?n->name:item->name);
    const char *label=n?node(n->parent)->name:dir?"Klasör":kind==NODE_ICAL?"Takvim":kind==NODE_WORD?"Belge":kind==NODE_PDF?"PDF":kind==NODE_VIDEO?"Video":kind==NODE_ARCHIVE?"ZIP":(kind==NODE_TABLE||kind==NODE_BOOK)?"Tablo":kind==NODE_NOTE?"Metin":kind==NODE_PICTURE?"Görüntü":kind==NODE_PROGRAM?"Uygulama":kind==NODE_AUDIO?"Ses":kind==NODE_SONG?"Melodi":"Veri";
    trunc_text(right(r)-237,mid,125,M13,th.subtle,label);
    if(dir)symbol(S_RIGHT,right(r)-32,mid-8,16,th.subtle);
    else {char str[32];size_str(str,sizeof str,n?n->len:item->bytes);endtext(right(r)-17,mid,M13,th.subtle,str);}
    hit(r,ITEM,i);
    if(!mode){
        Rect tick=box(r.x+10,mid-9,18,18);
        rounded(tick,6,marked[i]?th.accent:th.card,255);
        border(tick,6,marked[i]||is_hot(MARK,i)?th.accent:th.faint,220);
        if(marked[i])symbol(S_CHECK,tick.x+2,tick.y+2,14,WHITE);
        tip(inset(tick,-7),MARK,i,"Seç  ·  Boşluk");
    }
}
static void empty(Rect area){
    int x=cx(area),y=cy(area);
    bool live=mode&&!volume;
    int size=area.h<190?48:72;
    app_icon(live?I_SETUP:sources?I_FOLDER:I_TRANSFER,x-size/2,y-size+3,size);
    center(x,y+24,B18,th.ink,live?"Paylaşım için kurulum gerekli":sources?"Klasör boş":removable_count?"Uyumlu bölüm bulunamadı":"Bir USB bellek bağla");
    center(x,y+52,M14,th.subtle,live?"Deneme oturumunda USB’den dosya alabilirsin.":sources?"Bu klasörde gösterilecek dosya yok.":"FAT16, FAT32 ve exFAT bellekler salt okunur açılır.");
}
void transfer_draw(Rect r){
    int x=r.x+22,y=r.y+15,w=r.w-44;
    if(mode){refresh_local();if(!volume)count=0;}
    visible=max(1,(r.h-201)/44);
    offset_y=clamp(offset_y,0,max(0,count-visible));
    current=clamp(current,0,max(0,count-1));
    Rect tabs=box(x,y,238,40);
    rounded(tabs,12,th.field,255);
    chip(box(x+3,y+3,112,34),MODE,0,"İçe aktar",!mode);
    chip(box(x+118,y+3,117,34),MODE,1,"Dışa aktar",mode);
    if(!mode)tool(box(x+w-37,y+1,37,37),REFRESH,0,S_REFRESH,"Yenile · F5",false);
    char target[56]="Hedef   /   PRUVAPAY";
    if(mode&&volume)FMT(target,"PRUVAPAY   ·   %u MiB",disk_plan(volume).length>>11);
    endtext(x+w-(mode?3:48),y+20,M13,th.subtle,mode?target:volume?"USB ve paylaşım":"USB   /   Salt okunur");
    int pos=y+61;
    if(!mode&&sources){
        if(depth)tool(box(x,pos-5,32,35),UP,0,S_LEFT,"Üst klasör",false);
        int l=x+(depth?39:0);Fat *v=media+source;
        char label[110];FMT(label,"%s   /   %s",v->label,depth?folders[depth]:v->disk==volume?"Paylaşım":"USB bellek");
        trunc_text(l,pos+12,w-234,B16,th.ink,label);
        char size[26],line[55];disk_capacity(size,sizeof size,v->sectors);
        if(v->bits==EXFAT)FMT(line,"exFAT   ·   %s",size);
        else FMT(line,"FAT%u   ·   %s",v->bits,size);
        endtext(x+w-(sources>1?105:0),pos+12,M13,th.subtle,line);
        if(sources>1){
            char number[24];FMT(number,"%d / %d",source+1,sources);
            btn(box(x+w-89,pos-5,89,34),SOURCE,0,number,S_RIGHT,false,false);
        }
    }else{
        text(x,pos+12,B16,th.ink,mode?"Dosyalarım":"Kaynak");
        if(count){char line[48];FMT(line,"%d dosya",count);endtext(x+w-2,pos+12,M13,th.subtle,line);}
    }
    Rect area=box(x,y+98,w,r.h-187);
    card(area,14);
    if(!count)empty(area);
    else{
        int step=min(51,(area.h-12)/visible);
        for(int j=0;j<visible&&j+offset_y<count;j++)row(box(x+6,area.y+6+j*step,w-17,step-2),j+offset_y);
        if(count>visible){
            Rect track=box(right(area)-10,area.y+12,6,area.h-24);
            int high=max(18,track.h*visible/count);
            rounded(box(track.x,track.y+(track.h-high)*offset_y/(count-visible),5,high),3,th.faint,142);
            hit(track,SCROLL,high);
        }
    }
    int footer=bottom(r)-57;
    if(exchange_busy()){
        int pct=exchange_percent();
        const char *name=exchange_outgoing()?exchange_outgoing():exchange_group_name();
        char info[126];FMT(info,"Kopyalanıyor    %%%d     %s",pct,name?name:list[current].name);
        trunc_text(x+2,footer+8,w-168,M13,th.ink,info);
        Rect bar=box(x+2,footer+28,w-164,6);
        rounded(bar,3,th.line,255);bar.w=bar.w*pct/100;
        if(bar.w>0)rounded(bar,3,th.accent,255);
        btn(box(x+w-139,footer,139,39),CANCEL,0,"İptal",S_CLOSE,false,false);
        return;
    }
    if(picked&&!mode){
        char info[96];FMT(info,"%d öğe   ·   Belgeler",picked);
        trunc_text(x+1,footer+20,w-298,M13,*status?(bad?th.bad:th.subtle):th.subtle,*status?status:info);
        btn(box(x+w-289,footer,116,39),CLEAR,0,"Temizle",S_CLOSE,false,false);
        btn(box(x+w-166,footer,166,39),ACTION,0,"Seçimi aktar",S_DOWNLOAD,true,false);
        return;
    }
    bool open=!mode&&count&&list[current].directory;
    const char *action=mode?"Dışa aktar":open?"Klasörü aç":"İçe aktar";
    bool supported=mode||open||(count&&exchange_kind(list[current].name));
    btn(box(x+w-139,footer,139,39),ACTION,0,action,mode?S_ARROW:open?S_RIGHT:S_DOWNLOAD,true,!count||!supported);
    int space=w-154;
    if(open){
        btn(box(x+w-310,footer,164,39),COPY_DIR,0,"Klasörü aktar",S_DOWNLOAD,false,false);
        space-=171;
    }else if(!mode&&node(last)&&!fs_child(FS_TRASH,last)){
        btn(box(x+w-243,footer,97,39),VIEW,0,"Aç",S_EYE,false,false);
        space-=102;
    }
    const char *hint=mode?"PRUVAPAY kopyaları şifresizdir.":limited?"İlk 512 öğe gösteriliyor.":open?"Ctrl + Enter  ·  Klasörü aktar":"Boşluk  ·  Seç       Ctrl + A  ·  Tümü";
    trunc_text(x+1,footer+20,space,M13,*status?(bad?th.bad:th.good):th.subtle,*status?status:hint);
}
void transfer_event(Event e,Hit h){
    dirty=true;
    if(exchange_busy()){
        if((e.type==EV_KEY&&e.key==KEY_ESC)||(e.type==EV_RELEASE&&e.button==1&&h.action==CANCEL)){
            exchange_cancel();message("Aktarım iptal edildi.",false);logf_("Exchange: cancelled\n");
        }
        return;
    }
    int cmd=0,value=h.index;
    if(e.type==EV_SCROLL){offset_y+=e.scroll>0?2:-2;return;}
    if(e.type==EV_RELEASE&&e.button==1)cmd=h.action;
    if(e.type==EV_KEY){
        if(!mode&&count){
            if(e.key==KEY_ESC&&picked){clear_picks();status[0]=0;return;}
            if(e.key==KEY_A&&(e.mods&MOD_CTRL)){
                clear_picks();picked=count;
                memset(marked,1,count*sizeof marked[0]);
                last=-1;status[0]=0;return;
            }
            if(e.key==KEY_SPACE){mark(current,e.mods&MOD_SHIFT);return;}
            if(e.key==KEY_ENTER&&!picked&&(e.mods&MOD_CTRL)){
                mark(current,false);activate();return;
            }
        }
        if(e.key==KEY_1||e.key==KEY_2){cmd=MODE;value=e.key-KEY_1;}
        if(e.key==KEY_ENTER)cmd=ACTION;
        if(e.key==KEY_BACKSPACE)cmd=UP;
        if(e.key==KEY_TAB)cmd=SOURCE;
        if(e.key==KEY_F5)cmd=REFRESH;
        if(e.key==KEY_UP)current--;
        if(e.key==KEY_DOWN)current++;
        if(e.key==KEY_PGDN)current+=visible;
        if(e.key==KEY_PGUP)current-=visible;
        if(e.key==KEY_HOME)current=0;
        if(e.key==KEY_END)current=count-1;
        current=clamp(current,0,max(0,count-1));
        offset_y=clamp(offset_y,current-visible+1,current);
    }
    switch(cmd){
        case MODE:mode=value==1;if(!mode)scan();else load_dir();break;
        case UP:if(!mode&&depth){depth--;load_dir();}break;
        case REFRESH:scan();break;
        case SOURCE:if(!mode&&sources>1)select_source(source+1);break;
        case VIEW:if(!mode&&node(last))view_file(last);break;
        case ACTION:activate();break;
        case COPY_DIR:mark(current,false);activate();break;
        case MARK:mark(value,e.mods&MOD_SHIFT);break;
        case CLEAR:clear_picks();status[0]=0;break;
        case ITEM:
            if(!mode&&(picked||(e.mods&(MOD_CTRL|MOD_SHIFT)))){mark(value,e.mods&MOD_SHIFT);break;}
            if(value==current&&last_click&&now-last_click<470){last_click=0;activate();}
            else {current=value;last_click=now;}
            break;
        case SCROLL:offset_y=(e.y-h.r.y-value/2)*(count-visible)/max(1,h.r.h-value);break;
    }
}
