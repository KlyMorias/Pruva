/* Pruva's command shell. Commands use the same filesystem API as Files. */
#include "apps.h"
#include "parallel.h"
#include "filehash.h"
#include "network.h"
#include "sound.h"
enum { LINES=256, INPUT=300, HISTORY=32, ROW=22 };
enum { NORMAL,COMMAND,INFO,GOOD,WARN };
typedef struct {char text[400];int color;} Line;
static Line output[LINES];
static int first,nlines,offset_rows,max_rows;
static char line[INPUT],history[HISTORY][INPUT],draft[INPUT];
static int caret,current,hcount,hpos;
static bool selected;
static Color ink[]={0xdce6fb,0x95e4d3,0x95baff,0xbdedac,0xffaf95};

static void append(int color,const char *s,int len){
    if(nlines==LINES){first=(first+1)%LINES;nlines--;}
    Line *q=&output[(first+nlines++)%LINES];q->color=color;
    memcpy(q->text,s,len);q->text[len]=0;
}
static void printlines(int color,const char *s){
    const char *p=s;
    while(*p){
        if(*p=='\n'){append(color,s,p-s);s=++p;continue;}
        utf8_next(&p);
        if(p-s>=390){append(color,s,p-s);s=p;}
    }
    if(s!=p)append(color,s,p-s);
}
static void say(int color,const char *format,...) __attribute__((format(printf,2,3)));
static void say(int color,const char *format,...){
    char buf[640];
    va_list va;va_start(va,format);vfmt(buf,sizeof(buf),format,va);va_end(va);
    printlines(color,buf);
}
static bool eq(const char *a,const char *b){return !strcmp(a,b);}
static char *skip(char *s){while(*s==' ')s++;return s;}
static char *take(char **next){
    char *s=skip(*next);
    bool quote=*s=='"';
    if(quote)s++;
    char *p=s;
    while(*p&&*p!=(quote?'"':' '))p++;
    if(*p)*p++=0;
    *next=skip(p);return s;
}
static int resolve(const char *path){return fs_resolve(current,path);}
static void pwd(void){
    char path[FS_PATH];
    if(fs_path(current,path,sizeof path))printlines(NORMAL,path);
}
static void status(void){
    char buf[60],total[40];fs_size(buf,sizeof buf,fs_used());fs_size(total,sizeof total,fs_capacity());
    say(INFO,"%s  ·  x86-64  ·  %s  ·  %d × %d",RELEASE,boot->efi?"UEFI":"BIOS",sw,sh);
    say(NORMAL,"İşlemci    %s",cpu_name);
    say(NORMAL,"Çevrimiçi  %d / %d mantıksal işlemci  ·  %lu paralel çizim",
        processors_online(),processors_present(),parallel_count());
    say(NORMAL,"Bellek     %lu MiB  ·  Pruva alanı %lu / %u MiB",boot->memory_bytes>>20,heap_used>>20,boot->arena_mib);
    say(NORMAL,"PruvaFS    %s / %s  ·  %s",buf,total,volume?"Disk":"Deneme");
    say(NORMAL,"Ses        %s",sound_name());
    say(NORMAL,"Ağ         %s",net.connected?net.ip:net.available?net.device:"Çevrimdışı");
    say(NORMAL,"Çalışma    %lu dk %lu sn",now/60000,now/1000%60);
}
static void files_in(int dir){
    if(!folder(dir)){say(WARN,"Klasör bulunamadı.");return;}
    int n=0;
    for(int i=1;i<FS_MAX;i++)if(node(i)&&node(i)->parent==dir){
        char desc[48];file_label(i,desc,sizeof desc);
        say(folder(i)?INFO:NORMAL,"%s  %s    ·    %s",folder(i)?"[+]":"   ",node(i)->name,desc);
        n++;
    }
    if(!n)say(INFO,"Bu klasör boş.");
}
static void create(char *name,const char *data,bool dir){
    if(!valid_name(name)){say(WARN,"Geçerli bir ad gir. Boşluklu adları çift tırnak içine al.");return;}
    if(fs_lookup(current,name)>=0){say(WARN,"Bu ad kullanımda. Düzenlemek için aç komutunu kullan.");return;}
    int id=fs_create(current,dir?NODE_FOLDER:NODE_NOTE,name);
    if(id<0){say(WARN,"Dizin dolu veya yazmaya kapalı.");return;}
    if(!dir&&*data&&!fs_write(id,data,strlen(data))){
        fs_trash(id);fs_remove(id);say(WARN,"Yeterli boş alan yok.");return;
    }
    say(GOOD,"%s oluşturuldu.",name);
    logf_("Terminal: %s created\n",dir?"folder":"note");
}
static FileHash hash_job;
static bool hashing;
static u64 next_progress;
void term_tick(void){
    if(!folder(current)||fs_child(FS_TRASH,current))current=0;
    if(!hashing)return;
    u64 begin=millis();
    for(int i=0;i<12;i++){
        filehash_step(&hash_job);
        if(hash_job.error||hash_job.complete){
            if(hash_job.error)say(WARN,"Okuma hatası veya dosya işlem sırasında değişti.");
            else{
                char value[65];digest_text(hash_job.digest,value);
                say(GOOD,"%s",value);
                say(NORMAL,"%s   ·   %u bayt",node(hash_job.file)->name,hash_job.total);
                COPY(clipboard,value);clipboard_record();say(INFO,"SHA-256 özeti panoya kopyalandı.");
                logf_("Terminal: SHA256 complete file=%d\n",hash_job.file);
            }
            hashing=false;dirty=true;return;
        }
        if(millis()-begin>=8)break;
    }
    if(now>=next_progress){dirty=true;next_progress=now+100;}
}
static void group_command(const char *path,char **args,bool move){
    int id=resolve(path);char *dest=take(args);
    int target=resolve(dest);
    if(!*path||!*dest||*skip(*args)||!folder(target)||id<FS_FIRST){
        say(WARN,"Kullanım   %s kaynak hedef-klasör",move?"mv":"cp");return;
    }
    if(!flush_editors()){say(WARN,"Açık dosyalar kaydedilemedi.");return;}
    int copy;const char *err=fs_batch(&id,1,target,move,&copy);
    if(err){say(WARN,"%s",err);return;}
    say(GOOD,"%s  /  %s   %s",node(target)->name,node(copy)->name,move?"taşındı.":"kopyalandı.");
}
static void find_command(const char *part){
    if(!*part){say(WARN,"Bir dosya adı veya adın bir bölümünü gir.");return;}
    int found=0;
    for(int i=1;i<FS_MAX;i++){
        Node *n=node(i);if(!n||i==current||!fs_child(current,i)||fs_child(FS_TRASH,i)||!search_match(n->name,part))continue;
        say(folder(i)?INFO:NORMAL,"%s  /  %s",node(n->parent)->name,n->name);
        found++;
    }
    say(found?GOOD:INFO,"%d sonuç",found);
}
static void stat_command(const char *path){
    int id=resolve(path);
    if(!node(id)){say(WARN,"Öğe bulunamadı.");return;}
    Node *n=node(id);
    char size[40];file_label(id,size,sizeof size);
    say(INFO,"%s   ·   %s",n->name,size);
    if(id<FS_FIRST)return;
    Date d=n->modified;
    say(NORMAL,"%02d.%02d.%04d %02d:%02d:%02d   ·   %s",d.day,d.month,d.year,d.hour,d.minute,d.second,node(n->parent)->name);
    if(!folder(id)){
        say(NORMAL,"%u bayt   ·   %s",n->len,fs_chunked(id)?"Ek depolama":"Yerel alan");
        if(n->type==NODE_NOTE){
            int characters=0,words=0,rows=n->len?1:0;bool whitespace=true;
            const char *s=(const char *)fs_data(id);
            while(*s){
                u32 c=utf8_next(&s);characters++;
                if(c=='\n'&&*s)rows++;
                if(whitespace&&c>32)words++;
                whitespace=c<=32;
            }
            say(NORMAL,"%d satır   ·   %d sözcük   ·   %d karakter",rows,words,characters);
        }
    }
}
static void help(void){
    printlines(INFO,"KOMUTLAR    Tab ile ad tamamla, ↑ ve ↓ ile geçmişi gez.");
    printlines(NORMAL,"sistem   disk   ağ   tarih   kimim   geçmiş\n"
        "ls [yol]       Klasörü listele\n"
        "cd [yol]       Klasör değiştir    ·    pwd   Yolu göster\n"
        "mkdir ad       Klasör oluştur\n"
        "yaz ad metin   Yeni metin dosyası oluştur\n"
        "cat dosya      Metni oku          ·    aç ad   Dosya aç\n"
        "cp ad klasör   Kopyala            ·    mv ad klasör   Taşı\n"
        "ren ad yeni    Adı değiştir       ·    bul ad   Ara\n"
        "stat ad        Dosya bilgisi      ·    sha256 ad   Özet al\n"
        "incele ad      İçeriği göster     ·    aktar ad    Paylaş\n"
        "çöp ad         Çöp Kutusu’na taşı\n"
        "başlat ad      Uygulama aç        ·    tema   Görünümü değiştir\n"
        "kaydet         Diske yaz          ·    temizle   çık");
}
static void run_command(void){
    char cmdline[INPUT];COPY(cmdline,line);
    char *args=cmdline,*cmd=take(&args);
    if(!*cmd)return;
    say(COMMAND,"%s › %s",current?node(current)->name:"/",line);
    if(!hcount||!eq(history[hcount-1],line)){
        if(hcount==HISTORY){memmove(history,history+1,(HISTORY-1)*INPUT);hcount--;}
        COPY(history[hcount++],line);
    }
    char *all=args;
    if(eq(cmd,"başlat")||eq(cmd,"baslat")||eq(cmd,"start")){
        if(*all)for(int i=0;i<APP_SETUP;i++)if(search_match(apps[i].name,all)){launch(i,-1);return;}
        say(WARN,"Uygulama bulunamadı.");return;
    }
    if(eq(cmd,"echo")){say(NORMAL,"%s",all);return;}
    char *p=take(&args);
    if(eq(cmd,"yardım")||eq(cmd,"yardim")||eq(cmd,"help")||eq(cmd,"?"))help();
    else if(eq(cmd,"temizle")||eq(cmd,"clear")||eq(cmd,"cls"))nlines=first=0;
    else if(eq(cmd,"geçmiş")||eq(cmd,"gecmis")||eq(cmd,"history")){
        for(int i=0;i<hcount;i++)say(NORMAL,"%2d  %s",i+1,history[i]);
    }else if(eq(cmd,"sistem")||eq(cmd,"sysinfo")||eq(cmd,"ver"))status();
    else if(eq(cmd,"kimim")||eq(cmd,"whoami"))say(NORMAL,"%s",prefs.name);
    else if(eq(cmd,"tarih")||eq(cmd,"date")||eq(cmd,"saat")){
        char dt[80],tm[20];day_text(dt,sizeof dt,today,true);clock_text(tm,sizeof tm,today,true);
        say(INFO,"%s %s    %s",dt,days[day_of_week(today.year,today.month,today.day)],tm);
    }else if(eq(cmd,"disk")||eq(cmd,"df")){
        if(!drive_count)say(INFO,"Desteklenen disk bulunamadı.");
        for(int i=0;i<drive_count;i++){
            char cap[60];disk_capacity(cap,sizeof cap,drives[i].sectors);
            say(INFO,"%d   %s   %s   %s",i,drives[i].bus,drives[i].model,cap);
        }
        say(NORMAL,"PruvaFS   %u KiB yerel alan boş   ·   %s",(FS_CAP-state.used)>>10,volume?volume->bus:"Bellekte");
        if(fs_store_capacity()){
            char cap[40];fs_size(cap,sizeof cap,fs_store_capacity()-fs_store_used());
            say(NORMAL,"Ek depolama   %s kullanılmıyor",cap);
        }
    }else if(eq(cmd,"ağ")||eq(cmd,"ag")||eq(cmd,"ip")){
        if(!net.available){say(WARN,"Desteklenen kablolu ağ kartı yok.");return;}
        say(INFO,"%s   ·   %s",net.device,net.connected?"Bağlı":net.link?"IP bekleniyor":"Kablo yok");
        if(net.connected){
            say(NORMAL,"IPv4  %s    Ağ geçidi  %s    DNS  %s",net.ip,net.gateway,net.dns);
            say(NORMAL,"Alınan  %lu B    Gönderilen  %lu B",net.rx,net.tx);
        }
    }else if(eq(cmd,"tema")){switch_look();say(INFO,"%s görünüm",prefs.dark?"Koyu":"Açık");}
    else if(eq(cmd,"pwd"))pwd();
    else if(eq(cmd,"ls")||eq(cmd,"dir"))files_in(resolve(p));
    else if(eq(cmd,"cd")){
        int dir=*p?resolve(p):0;
        if(folder(dir)&&!fs_child(FS_TRASH,dir))current=dir;
        else say(WARN,"Klasör bulunamadı.");
    }else if(eq(cmd,"mkdir")||eq(cmd,"klasör"))create(p,"",true);
    else if(eq(cmd,"yaz")||eq(cmd,"touch"))create(p,args,false);
    else if(eq(cmd,"cp")||eq(cmd,"kopyala"))group_command(p,&args,false);
    else if(eq(cmd,"mv")||eq(cmd,"taşı")||eq(cmd,"tasi"))group_command(p,&args,true);
    else if(eq(cmd,"find")||eq(cmd,"bul"))find_command(p);
    else if(eq(cmd,"stat")||eq(cmd,"bilgi")||eq(cmd,"wc")){if(notes_flush())stat_command(p);}
    else if(eq(cmd,"ren")||eq(cmd,"rename")){
        char *name=take(&args);int id=resolve(p);
        if(!*p||!*name||*args||fs_child(FS_TRASH,id)||!fs_rename(id,name))
            say(WARN,"Ad değiştirilemedi. Eski ve yeni adı kontrol et.");
        else say(GOOD,"Yeni ad   %s",name);
    }else if(eq(cmd,"sha256")||eq(cmd,"özet")){
        int id=resolve(p);
        if(!*p||!flush_editors()||!filehash_start(&hash_job,id))say(WARN,"Geçerli bir dosya seç.");
        else {hashing=true;next_progress=0;}
    }else if(eq(cmd,"incele")||eq(cmd,"hex")||eq(cmd,"aktar")){
        int id=resolve(p);
        if(!*p||id<FS_FIRST||folder(id)||fs_child(FS_TRASH,id)||!flush_editors())say(WARN,"Geçerli bir dosya seç.");
        else launch(eq(cmd,"aktar")?APP_TRANSFER:APP_FILES,id);
    }else if(eq(cmd,"cat")||eq(cmd,"oku")){
        if(!notes_flush())return;
        int id=resolve(p);Node *n=node(id);
        if(n&&n->type==NODE_NOTE)printlines(NORMAL,(const char*)fs_data(id));
        else say(WARN,"Bir metin dosyası seç.");
    }else if(eq(cmd,"aç")||eq(cmd,"ac")||eq(cmd,"open")){
        int id=resolve(p);
        if(node(id))view_file(id);else say(WARN,"Dosya bulunamadı.");
    }else if(eq(cmd,"çöp")||eq(cmd,"cop")){
        int id=resolve(p);
        if(!*p||fs_child(id,current)||!editors_allow_trash(id)||!fs_trash(id))say(WARN,"Öğe taşınamadı.");
        else say(GOOD,"Dosyalar’dan geri yükleyebilirsin.");
    }else if(eq(cmd,"kaydet")||eq(cmd,"sync")){
        if(!save_changes())say(WARN,"Kayıt yapılamadı.");
        else if(!volume)say(INFO,"Deneme oturumunda veriler bellekte tutulur.");
        else say(GOOD,"PruvaFS   ·   Kayıt %lu diske yazıldı.",fs_generation);
    }else if(eq(cmd,"çık")||eq(cmd,"cik")||eq(cmd,"exit"))close_app(APP_TERM);
    else say(WARN,"Komut bulunamadı. Liste için yardım yaz.");
}
static void reset_input(void){
    line[0]=draft[0]=0;
    caret=offset_rows=0;hpos=hcount;
    selected=false;
}
void term_begin(int arg){
    current=folder(arg)?arg:0;
    hashing=false;first=nlines=hcount=0;reset_input();
    say(INFO,"Pruva Terminal   ·   %s",RELEASE);
    say(NORMAL,"Komutları listelemek için yardım yaz.  Ctrl + L ekranı temizler.");
    status();
}
static void complete(void){
    char *part=strchr(line,' ');
    if(!part)return;
    part=skip(part);
    if(*part=='"')part++;
    int found=-1;
    for(int i=1;i<FS_MAX;i++){
        Node *n=node(i);
        if(!n||n->parent!=current||!search_match(n->name,part))continue;
        if(found>=0){
            files_in(current);
            return;
        }
        found=i;
    }
    if(found<0)return;
    const char *s=node(found)->name;
    if(part[-1]=='"')part--;
    fmt(part,sizeof(line)-(part-line),strchr(s,' ')?"\"%s\"":"%s",s);
    caret=strlen(line);
}
void term_event(Event e,Hit h){
    (void)h;
    if(e.type==EV_SCROLL){offset_rows=clamp(offset_rows-e.scroll*4,0,max_rows);dirty=true;return;}
    if(e.type!=EV_KEY)return;
    if(hashing){
        if(e.key==KEY_ESC||(e.key==KEY_C&&(e.mods&MOD_CTRL))){
            hashing=false;dirty=true;say(INFO,"İşlem iptal edildi.");
        }
        return;
    }
    if(e.key==KEY_ENTER){run_command();reset_input();}
    else if(e.key==KEY_TAB)complete();
    else if(e.key==KEY_UP||e.key==KEY_DOWN){
        if(hpos==hcount)COPY(draft,line);
        hpos=clamp(hpos+(e.key==KEY_UP?-1:1),0,hcount);
        COPY(line,hpos==hcount?draft:history[hpos]);
        caret=strlen(line);selected=false;
    }else if(e.key==KEY_PGUP||e.key==KEY_PGDN){
        offset_rows=clamp(offset_rows+(e.key==KEY_PGUP?10:-10),0,max_rows);
    }else if(e.key==KEY_L&&(e.mods&MOD_CTRL)){first=nlines=offset_rows=0;}
    else if(e.key==KEY_C&&(e.mods&MOD_CTRL)&&!selected)reset_input();
    else if(edit_line(e,line,sizeof(line),&caret,&selected))offset_rows=0;
    dirty=true;
}
void term_draw(Rect r){
    if(!folder(current))current=0;
    Rect pane=inset(r,9);
    rounded(pane,8,0x0e1821,255);
    int x=pane.x+19,y=pane.y+22,w=pane.w-38;
    int label_w=min(w-139,tw(B14,prefs.name)+tw(M14,node(current)->name)+100);
    char label[200];
    FMT(label,"%s   /   %s",prefs.name,current?node(current)->name:"Ana Klasör");
    symbol(S_FOLDER,x,y-9,18,0x94c8ff);
    trunc_text(x+28,y,label_w-28,M14,0xd4e6ff,label);
    endtext(right(pane)-19,y,M13,0x9cb1ce,volume?"PruvaFS":"Bellek");
    fill(box(x,y+20,w,1),0x32425b,230);
    int input_y=bottom(pane)-30;
    int rows=max(1,(input_y-32-(y+23))/ROW);
    /* Keep the original text for reflow when a window is resized. */
    struct {const char *p;u16 len,color;} parts[LINES*14];
    int count=0,cols=max(34,w*64/579-1);
    for(int i=0;i<nlines;i++){
        Line *l=output+(first+i)%LINES;
        const char *s=l->text;
        do{
            const char *p=s;
            for(int j=0;j<cols&&*s;j++)utf8_next(&s);
            if(count<COUNT(parts))parts[count++]=(typeof(parts[0])){p,s-p,l->color};
        }while(*s);
    }
    max_rows=max(0,count-rows);offset_rows=min(max_rows,offset_rows);
    int start=max_rows-offset_rows;
    for(int i=0;i<rows&&start+i<count;i++){
        char q[402];
        int len=parts[start+i].len;
        memcpy(q,parts[start+i].p,len);q[len]=0;
        text(x,y+43+i*ROW,CODE15,ink[parts[start+i].color],q);
    }
    if(max_rows){
        int total=input_y-y-60,hh=max(20,total*rows/count);
        rounded(box(right(pane)-8,y+34+start*(total-hh)/max_rows,4,hh),2,0x8eacd7,144);
    }
    rounded(box(x-7,input_y-19,w+14,38),9,0x203240,226);
    if(hashing){
        char buf[72];
        FMT(buf,"SHA-256   %u / %u KiB   ·   Ctrl + C ile iptal",hash_job.position>>10,hash_job.total>>10);
        text(x+5,input_y,CODE14,0x8fe3dc,buf);return;
    }
    text(x+5,input_y,B19,0x95e4d3,"›");
    Rect prev=clip;clip=intersect(clip,box(x+26,input_y-17,w-31,34));
    int delta=twn(CODE15,line,caret);
    int startx=x+26-max(0,delta-(w-36));
    if(selected)rounded(box(startx,input_y-11,tw(CODE15,line),22),3,0x406297,255);
    text(startx,input_y,CODE15,0xf3f6ff,line);
    if(!selected&&foreground()==APP_TERM)fill(box(startx+delta,input_y-9,2,18),0x83f7dc,255);
    clip=prev;
}
