/* Ses Kaydı. Only a confirmation in this window can arm the input.
 * Pause, window close, session lock and every exclusive system screen
 * disconnect the input. A failed save never discards captured audio. */
#include "apps.h"
#include "sound.h"
#include "record.h"

enum { START=1, PAUSE, FINISH, MODE, LISTEN, SELECT, RENAME, EXPORT, DISCARD };
static Recording take;
static struct {
    bool armed,stereo,error;
    int selected,top,rows;
    u32 revision;
    u64 redraw;
    char title[FS_NAME];
} rec;

static bool valid(int id){
    Node *n=node(id);
    return id>=FS_FIRST&&n&&n->type==NODE_AUDIO&&n->parent==FS_MUSIC&&name_suffix(n->name,".wav");
}
static bool selected(void){return valid(rec.selected)&&rec.revision==file_revision[rec.selected];}
static void select(int id){
    rec.selected=id;rec.revision=valid(id)?file_revision[id]:0;
    dirty=true;
}
static int entries(int *ids){
    int n=0;
    for(int i=FS_MAX-1;i>=FS_FIRST;i--)if(valid(i))ids[n++]=i;
    return n;
}
static void duration(char *s,int cap,int ms){
    fmt(s,cap,"%02d:%02d",ms/60000,(ms/1000)%60);
}
static int elapsed(void){
    return take.hz?(int)((u64)take.bytes*1000/record_rate(&take)):0;
}
bool recorder_active(void){return rec.armed;}
void recorder_badge(int x,int y){
    char s[16];duration(s,sizeof s,elapsed());
    rounded(box(x,y,87,24),12,0xb62534,255);
    circle(x+14,y+12,4,WHITE,255);
    center(x+50,y+12,B13,WHITE,s);
}
void recorder_begin(int arg){
    int ids[FS_MAX],n=entries(ids);
    if(valid(arg))select(arg);
    else if(!selected())select(n?ids[0]:-1);
    rec.top=0;
}
static void halt(void){
    if(!rec.armed)return;
    rec.armed=false;
    if(!sound_record_end())toast(S_WARNING,"Ses girişi yanıt vermedi. Sistemi yeniden başlat.");
    record_gap(&take);dirty=true;
}
static bool arm(void){
    if(!sound_record_begin()){
        toast(S_WARNING,"Ses girişi başlatılamadı.");
        return false;
    }
    rec.armed=true;rec.redraw=0;dirty=true;
    return true;
}
static bool start(int mode,const char *s){
    (void)s;
    if(take.hz||!windows[APP_RECORDER].open||ui_mode!=MODE_DESKTOP)return true;
    int space=fs_max_stream();
    if(space<RECORD_HEADER+(mode?192000:32000)||page_largest()<RECORD_PAGE){
        modal_error("Diskte veya bellekte kayıt için yeterli alan yok.");return false;
    }
    record_init(&take,mode,space-RECORD_HEADER);
    Date d=get_date(prefs.timezone);
    FMT(rec.title,"Kayıt %04d-%02d-%02d %02d.%02d.%02d",d.year,d.month,d.day,d.hour,d.minute,d.second);
    rec.error=false;
    if(!arm())record_reset(&take);
    return true;
}
static bool discard(int id,const char *s){
    (void)id;(void)s;
    halt();record_reset(&take);rec.error=false;dirty=true;
    return true;
}
static bool save(void){
    if(!take.hz)return true;
    if(!take.bytes){
        record_reset(&take);rec.error=false;
        toast(S_INFO,"Ses örneği alınamadı.");return true;
    }
    int id=fs_unique(FS_MUSIC,NODE_AUDIO,rec.title,".wav");
    int bytes=take.bytes+RECORD_HEADER;
    bool ok=false;
    if(id>=0){
        RecordSource src={.rec=&take};
        if(fs_store_capacity()&&bytes>=FS_CHUNK)
            ok=fs_stream_write(id,bytes,record_read,&src);
        else{
            u8 *dest=fs_staging(bytes);
            ok=dest&&record_read(&src,dest,bytes)&&fs_publish_staged(id,bytes);
        }
    }
    if(!ok){
        if(id>=0){fs_trash(id);fs_remove(id);}
        rec.error=true;dirty=true;
        toast(S_WARNING,"Kayıt bellekte. Yer açıp yeniden kaydet.");
        return false;
    }
    logf_("Recorder: saved id=%d ms=%d hz=%d channels=%d peak=%d bytes=%d\n",
        id,elapsed(),take.hz,take.channels,take.peak,bytes);
    rec.top=0;select(id);rec.error=false;record_reset(&take);
    if(!volume)toast(S_INFO,"Ses Müzik klasöründe, geçici bellekte.");
    else if(!fs_save())toast(S_WARNING,"Ses kaydı bellekte. Diske yazılamadı.");
    else toast(S_CHECK,"Ses Müzik klasörüne kaydedildi.");
    return true;
}
/* The input ring has at most 64 periods. No hardware response can
 * keep the desktop in this loop indefinitely. */
static bool drain(void){
    i16 stereo[CAPTURE_FRAMES*2];
    bool ok=true;
    for(int k=0;k<64;k++){
        int n=sound_record_read(stereo);
        if(!n)break;
        if(n<0||!record_pcm(&take,stereo,n)){ok=false;break;}
    }
    secure_erase(stereo,sizeof stereo);
    return ok;
}
bool recorder_finish(void){
    if(rec.armed){drain();halt();}
    return save();
}
void recorder_tick(void){
    if(!rec.armed)return;
    if(!drain()){
        bool full=take.bytes>=take.limit;
        halt();
        if(save())toast(S_INFO,full?"Kayıt sınırına ulaşıldı.":"Ses girişi kesildi. Alınan bölüm korundu.");
        return;
    }
    if(now>=rec.redraw){
        rec.redraw=now+(foreground()==APP_RECORDER?80:360);
        dirty=true;
    }
}
static void toggle_record(void){
    if(take.hz){
        if(rec.error){save();return;}
        if(rec.armed){
            bool ok=drain();halt();
            if(!ok){save();return;}
            logf_("Recorder: pause ms=%d\n",elapsed());
        }else if(arm())logf_("Recorder: resume ms=%d\n",elapsed());
        return;
    }
    const char *name=sound_input_name();
    if(!name){toast(S_WARNING,"Desteklenen ses girişi bulunamadı.");return;}
    char caption[245];
    FMT(caption,"%s kullanılacak. Pencereyi küçültsen de kayıt sürer. Durdurduğunda ses Müzik klasörüne WAV olarak kaydedilir.",name);
    confirm_action("Ses kaydı başlatılsın mı?",caption,"Kaydı başlat",rec.stereo,start);
}
static void action(int cmd,int p){
    switch(cmd){
        case START:case PAUSE:toggle_record();break;
        case FINISH:recorder_finish();break;
        case MODE:if(!take.hz){rec.stereo=p!=0;dirty=true;}break;
        case DISCARD:
            if(take.hz&&!rec.armed)
                confirm_action("Kaydı sil","Henüz kaydedilmemiş ses silinecek. Bu işlem geri alınamaz.","Sil",0,discard);
            break;
        case SELECT:if(valid(p))select(p);break;
        case LISTEN:if(selected()&&!rec.armed)launch(APP_PLAYER,rec.selected);break;
        case RENAME:if(selected())rename_file(rec.selected);break;
        case EXPORT:if(selected()&&!rec.armed)launch(APP_TRANSFER,rec.selected);break;
    }
}
void recorder_event(Event e,Hit h){
    if(e.type==EV_RELEASE&&e.button==1){action(h.action,h.index);return;}
    if(e.type==EV_SCROLL){rec.top+=e.scroll;dirty=true;return;}
    if(e.type!=EV_KEY)return;
    if(e.mods&MOD_CTRL){
        if(e.key==KEY_S)action(FINISH,0);
        if(e.key==KEY_E)action(EXPORT,0);
        return;
    }
    switch(e.key){
        case KEY_1:case KEY_2:action(MODE,e.key==KEY_2);break;
        case KEY_S:action(FINISH,0);break;
        case KEY_ENTER:action(LISTEN,0);break;
        case KEY_SPACE:action(START,0);break;
        case KEY_F2:action(RENAME,0);break;
        case KEY_DELETE:action(DISCARD,0);break;
        case KEY_UP:case KEY_DOWN:{
            int ids[FS_MAX],n=entries(ids),i=0;
            if(!n)return;
            while(i<n&&ids[i]!=rec.selected)i++;
            i=clamp(i+(e.key==KEY_UP?-1:1),0,n-1);select(ids[i]);
            rec.top=clamp(rec.top,max(0,i-rec.rows+1),i);break;
        }
    }
}

static void library(Rect r){
    int ids[FS_MAX],n=entries(ids);
    rec.rows=max(1,(r.h-117)/61);
    rec.top=clamp(rec.top,0,max(0,n-rec.rows));
    if(!selected()&&n)select(ids[0]);
    text(r.x+19,r.y+28,B18,th.ink,"Kayıtlar");
    char count[16];FMT(count,"%d",n);
    endtext(right(r)-19,r.y+28,M13,th.subtle,count);
    if(!n){
        symbol(S_RECORDER,cx(r)-16,cy(r)-50,32,th.faint);
        center(cx(r),cy(r)+4,B14,th.subtle,"Henüz kayıt yok");
        center(cx(r),cy(r)+29,M12,th.subtle,"Müzik klasörü · WAV");
    }
    for(int i=0;i<rec.rows&&i+rec.top<n;i++){
        int id=ids[i+rec.top];
        Node *f=node(id);
        Rect item=box(r.x+10,r.y+54+i*61,r.w-20,56);
        if(rec.selected==id||is_hot(SELECT,id))
            rounded(item,12,rec.selected==id?th.selected:th.hover,255);
        char name[FS_NAME],size[32],detail[80];COPY(name,f->name);name[strlen(name)-4]=0;
        size_str(size,sizeof size,f->len);
        FMT(detail,"%02d.%02d   %02d:%02d    %s",f->modified.day,f->modified.month,f->modified.hour,f->modified.minute,size);
        trunc_text(item.x+13,item.y+18,item.w-22,B14,th.ink,name);
        trunc_text(item.x+13,item.y+39,item.w-22,M12,th.subtle,detail);
        tip(item,SELECT,id,f->name);
    }
    if(n>rec.rows){
        int h=rec.rows*61,y=rec.top*h/n;
        rounded(box(right(r)-5,r.y+53+y,3,h*rec.rows/n),2,th.faint,177);
    }
    fill(box(r.x+17,bottom(r)-59,r.w-34,1),th.line,215);
    if(selected()){
        int y=bottom(r)-47;
        if(!rec.armed)tool(box(r.x+15,y,38,36),LISTEN,0,S_PLAY,"Dalga’da dinle · Enter",false);
        tool(box(cx(r)-19,y,38,36),RENAME,0,S_PEN,"Yeniden adlandır · F2",false);
        if(!rec.armed)tool(box(right(r)-53,y,38,36),EXPORT,0,S_ARROWS,"Dışa aktar · Ctrl + E",false);
    }
}
static void meter(Rect r){
    Color tone=th.dark?0xff706b:0xd92840;
    int y=cy(r);
    for(int i=0;i<5;i++){
        int x=r.x+i*r.w/4;
        fill(box(x,r.y+3,1,r.h-6),th.line,125);
        for(int j=1;j<5&&i<4;j++)fill(box(x+r.w*j/20,y-4,1,9),th.faint,75);
    }
    int n=min(r.w/4,RECORD_PEAKS);
    for(int k=0;k<n;k++){
        int col=take.columns-n+k;
        int value=col<0?0:take.graph[col%RECORD_PEAKS];
        int h=clamp(value*(r.h/2-3)/23500,1,r.h/2);
        rounded(box(right(r)-4*(n-k),y-h,2,h*2),1,value?tone:th.faint,value?255:155);
    }
    int blocks=40,w=min(9,r.w/blocks);
    for(int i=0;i<blocks;i++){
        bool on=take.level*blocks>32767*i;
        rounded(box(cx(r)-w*blocks/2+i*w,bottom(r)+17,w-2,6),2,
            on?(i>36?tone:i>29?0xd59a26:0x18aa7b):th.line,225);
    }
}
void recorder_draw(Rect r){
    int sidebar=clamp(r.w/3,194,242);
    window_paper(r,sidebar);
    library(box(r.x,r.y,sidebar,r.h));
    Rect main=box(r.x+sidebar,r.y,r.w-sidebar,r.h);
    int x=cx(main),y=r.y+34,base=bottom(r)-80;
    const char *input=sound_input_name();
    bool busy=take.hz!=0;
    if(!busy){
        Rect switcher=box(x-128,y-19,256,38);
        rounded(switcher,19,th.line,155);
        for(int i=0;i<2;i++){
            Rect b=box(x-125+125*i,y-16,125,32);
            bool active=i==rec.stereo;
            if(active||is_hot(MODE,i))rounded(b,16,th.card,active?255:128);
            center(cx(b),cy(b),B14,active?th.ink:th.subtle,i?"Stüdyo":"Konuşma");
            tip(b,MODE,i,i?"48 kHz stereo · 2":"16 kHz mono · 1");
        }
    }else{
        circle(x-63,y,5,rec.armed?0xfc4540:th.faint,255);
        center(x+9,y,B14,th.ink,rec.error?"Kaydedilemedi":rec.armed?"Kaydediliyor":"Duraklatıldı");
    }
    char time[20],stamp[16],size[24],note[100];int ms=elapsed();
    duration(stamp,sizeof stamp,ms);FMT(time,"%s.%d",stamp,ms/100%10);
    int clock=y+(r.h<420?59:77);
    center(x,clock,r.h<420?H40:H54,th.ink,time);
    if(busy){
        size_str(size,sizeof size,take.bytes+RECORD_HEADER);
        duration(stamp,sizeof stamp,(take.limit-take.bytes)/(record_rate(&take)/1000));
        FMT(note,"%s   ·   Kalan %s",size,stamp);
    }else COPY(note,rec.stereo?"48 kHz   ·   Stereo   ·   WAV":"16 kHz   ·   Mono   ·   WAV");
    center(x,clock+37,M13,th.subtle,note);
    int top=clock+66,h=max(32,base-top-74);
    meter(box(main.x+38,top,main.w-76,h));
    Color red=th.dark?0xff5957:0xea353c;
    if(busy){
        btn(box(x-153,base-21,147,42),rec.error?DISCARD:PAUSE,0,
            rec.error?"Sil":rec.armed?"Duraklat":"Sürdür",rec.error?S_TRASH:rec.armed?S_PAUSE:S_PLAY,false,false);
        btn(box(x+6,base-21,147,42),FINISH,0,"Kaydet",S_STOP,true,false);
    }else{
        circle(x,base,33,th.faint,124);
        circle(x,base,31,th.surface,255);
        circle(x,base,is_hot(START,0)?28:25,input?red:th.faint,255);
        if(input)tip(box(x-33,base-33,66,66),START,0,"Ses kaydı başlat · Boşluk");
    }
    center(x,bottom(r)-23,M13,th.subtle,input?input:"Desteklenen ses girişi bulunamadı");
}
