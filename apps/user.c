/* Host for independently scheduled, unprivileged native programs. */
#include "apps.h"
#include "task.h"
#include "filehash.h"
enum { CANVAS=1,RESTART };
typedef struct { Task task;Rect canvas;int package; } App;
static App orbit={.package=A_ORBIT},sand={.package=A_SAND},studio={.package=-1};
static bool external;
const Task *user_details(int id){return id==APP_ORBIT?&orbit.task:id==APP_SAND?&sand.task:id==APP_STUDIO&&external?&studio.task:NULL;}
static void start(App *a){
    size_t bytes;
    const void *binary=application_package(a->package,&bytes);
    task_start_named(&a->task,binary,bytes,a==&orbit?"Yörünge":"Kumsal");dirty=true;
}
static void schedule(App *a,int id){
    Task *t=&a->task;
    Window *w=&windows[id];
    if(!w->open||w->hidden||w->space!=active_space||!t->active)return;
    int front=foreground();
    if(front>=0&&front!=id&&windows[front].maximized)return;
    PvaInput *s=&t->input;
    s->year=today.year;s->month=today.month;s->day=today.day;
    s->hour=today.hour;s->minute=today.minute;s->second=today.second;
    s->focused=front==id&&!modal_open&&!popup;
    s->dark=prefs.dark;s->reduced_motion=prefs.reduce_motion;s->accent=th.accent;
    memset(s->held,0,sizeof s->held);
    if(s->focused){
        memcpy(s->held,keys_down,sizeof s->held);
        s->buttons=pressed.owner==id&&pressed.action==CANVAS?pointer_buttons:0;
    }else s->buttons=0;
    if(task_run(t)){
        if(t->closed){if(id==APP_STUDIO)user_close(id);else close_app(id);}
        if(t->closed||t->error)dirty=true;
        else animation_request(id);
    }
}
void user_tick(void){schedule(&orbit,APP_ORBIT);schedule(&sand,APP_SAND);if(external)schedule(&studio,APP_STUDIO);}
void user_close(int id){
    if(id==APP_STUDIO){external=false;task_stop(&studio.task);}
    else task_stop(id==APP_ORBIT?&orbit.task:&sand.task);
}
static int label_font(int scale,int width){
    static const int normal[]={M13,M14,B16,B18,B20,H26};
    static const int reduced[]={M11,M12,B13,B15,B18,H22};
    static const int big[]={M16,M18,B20,B24,B28,H36};
    return (width>=1100?big:width<=725?reduced:normal)[scale];
}
static void draw(App *a,Rect r){
    Task *t=&a->task;
    if(t->error){
        center(cx(r),cy(r)-30,B20,th.ink,"Program durduruldu");
        center(cx(r),cy(r)+8,M15,th.subtle,t->error);
        btn(box(cx(r)-86,cy(r)+44,172,42),RESTART,0,"Yeniden dene",S_RESTART,true,false);
        return;
    }
    rounded(r,16,0x0b1428,255);
    fill(box(r.x,r.y,r.w,21),0x0b1428,255);
    int width=min(r.w,r.h*16/9);
    int height=width*9/16;
    Rect b=box(cx(r)-width/2,cy(r)-height/2,width,height);
    a->canvas=b;hit(b,CANVAS,0);
    if(!t->frames){
        center(cx(r),cy(r),M16,0xb0c4e8,"Hazırlanıyor…");return;
    }
    PvaSurface *v=t->surface;
    blit_image(b,&v->pixels[0][0],PVA_W,PVA_H,12);
    Rect old=clip;clip=intersect(clip,b);
    for(u32 i=0;i<v->count;i++){
        PvaLabel *l=v->labels+i;
        int x=b.x+l->x*b.w/PVA_W,y=b.y+l->y*b.h/PVA_H;
        int f=label_font(l->scale,b.w);
        if(l->align==PVA_ALIGN_RIGHT)endtext(x,y,f,l->color,l->text);
        else if(l->align==PVA_ALIGN_CENTER)center(x,y,f,l->color,l->text);
        else text(x,y,f,l->color,l->text);
    }
    clip=old;
}
static void input(App *a,Event e,Hit h){
    PvaInput *s=&a->task.input;
    if(e.type==EV_KEY){
        if(a->task.error&&e.key==KEY_ENTER)start(a);
        else{s->key=e.key;s->mods=e.mods;s->character=e.ch;}
        return;
    }
    if(e.type==EV_RELEASE&&h.action==RESTART){start(a);return;}
    if(!a->canvas.w||h.action!=CANVAS)return;
    s->x=(e.x-a->canvas.x)*PVA_W/a->canvas.w;
    s->y=(e.y-a->canvas.y)*PVA_H/a->canvas.h;
    if(e.type==EV_PRESS)s->pressed|=e.button;
    if(e.type==EV_RELEASE)s->released|=e.button;
    if(e.type==EV_SCROLL)s->scroll=clamp(s->scroll+e.scroll,-16,16);
    if(e.type==EV_MOVE)a->task.deadline=0;
}
void orbit_begin(int arg){(void)arg;start(&orbit);}
void orbit_draw(Rect r){draw(&orbit,r);}
void orbit_event(Event e,Hit h){input(&orbit,e,h);}
void sand_begin(int arg){(void)arg;start(&sand);}
void sand_draw(Rect r){draw(&sand,r);}
void sand_event(Event e,Hit h){input(&sand,e,h);}

/* Atölye: keep physical storage, program selection, trust and execution
 * separate. Importing, indexing and selecting a package never runs it. */
enum { PACKAGE=10, ADD, RUN, STOP, RECORDS, LIBRARY, SELECT_SAVE, ERASE_SAVE };
static bool records;
static int selection,top,lines;
static u8 deleting[32];
static void records_open(void){
    records=true;selection=top=0;lines=1;dirty=true;
    logf_("Studio: storage records=%d\n",appdata_count());
}
static bool used_by_program(const u8 id[32]){
    const Task *list[]={&orbit.task,&sand.task,&studio.task};
    for(int i=0;i<COUNT(list);i++){
        if(list[i]->active&&!memcmp(id,list[i]->identity,32))return true;
    }
    return false;
}
static bool erase_record(int index,const char *line){
    (void)line;
    AppRecord record;
    if(!records||!appdata_info(index,&record)||memcmp(record.id,deleting,32)){
        modal_error("Kayıt değişti. Vazgeçip yeniden seç.");return false;
    }
    if(used_by_program(deleting)){modal_error("Önce çalışan programı kapat.");return false;}
    if(!appdata_delete(deleting)){
        modal_error("Kayıt silinemedi. Depolamayı kontrol et.");return false;
    }
    selection=max(0,min(selection,appdata_count()-1));
    top=min(top,selection);
    logf_("Studio: record deleted count=%d\n",appdata_count());
    toast(S_TRASH,"Program kaydı silindi.");dirty=true;return true;
}
static void ask_delete(void){
    AppRecord record;
    if(!appdata_info(selection,&record))return;
    if(used_by_program(record.id)){
        toast(S_WARNING,"Kayıt kullanımda. Önce programı kapat.");
        logf_("Studio: record in use\n");
        return;
    }
    memcpy(deleting,record.id,32);
    char message[230];
    FMT(message,"“%s” uygulamasının kaydı silinecek. Programı tekrar açtığında ilk ayarlarından başlayacak.",record.name);
    confirm_action("Uygulama kaydı silinsin mi?",message,"Kaydı sil",selection,erase_record);
}
static void records_draw(Rect r){
    window_paper(r,0);
    int x=r.x+25,y=r.y+33,w=r.w-50,n=appdata_count();
    tool(box(x-3,y-19,38,38),LIBRARY,0,S_LEFT,"Programlara dön   ·   Esc",false);
    text(x+51,y,B22,th.ink,"Uygulama kayıtları");
    char usage[50];FMT(usage,"%d / %d",n,APP_DATA_MAX);
    endtext(x+w,y,M14,th.subtle,usage);
    trunc_text(x,y+40,w,R14,th.subtle,volume?
        "Her program kendi sürümüne ait en fazla 64 KiB veri saklayabilir.":
        "Geçici oturumdaki kayıtlar bilgisayar kapanınca silinir.");
    lines=max(1,(r.h-177)/65);
    top=clamp(top,0,max(0,n-lines));
    if(!n){
        symbol(S_DISK,cx(r)-24,cy(r)-53,48,th.faint);
        center(cx(r),cy(r)+27,B18,th.ink,"Henüz kayıt yok");
        center(cx(r),cy(r)+58,M14,th.subtle,"Kaydetme özelliği olan bir program aç.");
    }
    for(int i=top;i<min(n,top+lines);i++){
        AppRecord record;
        if(!appdata_info(i,&record))break;
        Rect row=box(x,y+66+(i-top)*65,w-(n>lines?12:0),59);
        bool selected=i==selection;
        if(selected||is_hot(SELECT_SAVE,i))rounded(row,14,selected?th.selected:th.hover,255);
        else card(row,14);
        if(selected)border(row,14,th.accent,155);
        symbol(S_SAVE,x+17,cy(row)-11,22,th.subtle);
        char sum[65],detail[108];
        digest_text(record.id,sum);sum[24]=0;
        FMT(detail,"SHA-256    %s…",sum);
        trunc_text(x+53,cy(row)-10,w-209,B15,th.ink,record.name);
        trunc_text(x+53,cy(row)+12,w-209,M13,th.subtle,detail);
        fs_size(usage,sizeof usage,record.length);
        endtext(right(row)-19,cy(row)-8,B14,th.ink,usage);
        endtext(right(row)-19,cy(row)+12,M12,th.subtle,used_by_program(record.id)?"Kullanımda":"Kapalı");
        hit(row,SELECT_SAVE,i);
    }
    if(n>lines){
        int track=lines*65-6,len=max(12,track*lines/n);
        rounded(box(x+w-4,y+66+top*(track-len)/(n-lines),4,len),2,th.faint,196);
    }
    btn(box(x,bottom(r)-62,149,39),LIBRARY,0,"Programlar",S_CODE,false,false);
    if(n)btn(box(x+w-151,bottom(r)-62,151,39),ERASE_SAVE,0,"Kaydı sil…",S_TRASH,false,false);
}
static void records_input(Event e,Hit h){
    int n=appdata_count();
    if(e.type==EV_KEY){
        if(e.key==KEY_ESC||(e.key==KEY_K&&(e.mods&MOD_CTRL)))records=false;
        if(e.key==KEY_UP)selection--;
        if(e.key==KEY_DOWN)selection++;
        if(e.key==KEY_HOME)selection=0;
        if(e.key==KEY_END)selection=n-1;
        if(e.key==KEY_PGUP)selection-=lines;
        if(e.key==KEY_PGDN)selection+=lines;
        if(e.key==KEY_DELETE)ask_delete();
    }else if(e.type==EV_SCROLL)selection+=e.scroll;
    else if(e.type==EV_RELEASE&&e.button==1){
        if(h.action==LIBRARY)records=false;
        if(h.action==SELECT_SAVE)selection=h.index;
        if(h.action==ERASE_SAVE)ask_delete();
    }else return;
    selection=clamp(selection,0,max(0,n-1));
    top=clamp(top,max(0,selection-lines+1),selection);
    dirty=true;
}

static int selected,first,shown;
static int packages[FS_MAX];
static u32 consent_revision,hash_revision;
static int hash_id;
static char hash_a[33],hash_b[33],running_name[FS_NAME];
static bool program_file(int i){
    Node *n=node(i);return n&&n->type==NODE_PROGRAM&&!fs_child(FS_TRASH,i);
}
static int library(void){
    packages[0]=-1;packages[1]=-2;
    int count=2;
    for(int i=FS_FIRST;i<FS_MAX;i++)if(program_file(i))packages[count++]=i;
    if(selected>=0&&!program_file(selected))selected=-1;
    return count;
}
static int find_index(int n){
    for(int i=0;i<n;i++)if(packages[i]==selected)return i;
    return 0;
}
static const char *display_name(int i){return i<0?apps[i==-1?APP_ORBIT:APP_SAND].name:node(i)->name;}
static int package_icon(int i){return i==-1?I_ORBIT:i==-2?I_SAND:I_STUDIO;}
static void fingerprint(int id){
    if(hash_id==id&&hash_revision==file_revision[id])return;
    u8 sum[32];const char *hex="0123456789abcdef";
    if(!fs_fingerprint(id,sum)){COPY(hash_a,"Veri hatası");*hash_b=0;hash_id=-1;return;}
    for(int j=0;j<32;j++){
        char *s=(j<16?hash_a:hash_b)+2*(j%16);
        s[0]=hex[sum[j]>>4];s[1]=hex[sum[j]&15];
    }
    hash_id=id;hash_revision=file_revision[id];
}
static bool execute(int id,const char *line){
    (void)line;
    if(selected!=id||!program_file(id)||consent_revision!=file_revision[id]){
        modal_error("Paket değişti. Vazgeç ve yeniden seç.");return false;
    }
    Node *n=node(id);
    if(!task_start_named(&studio.task,fs_data(id),n->len,n->name)){
        modal_error(studio.task.error);return false;
    }
    COPY(running_name,n->name);external=true;
    logf_("Studio: approved file=%d size=%u\n",id,n->len);
    dirty=true;return true;
}
static void ask_run(void){
    if(selected<0){launch(selected==-1?APP_ORBIT:APP_SAND,-1);return;}
    if(!program_file(selected))return;
    if(!user_nx()||!use_irq_timer){toast(S_WARNING,"Harici program için NX ve kesme zamanlayıcısı gerekli.");return;}
    if(!pva_header(fs_data(selected),node(selected)->len,NULL)){
        toast(S_WARNING,"Geçersiz uygulama paketi.");return;
    }
    consent_revision=file_revision[selected];
    char message[244];FMT(message,"%s\nBu paket imzasız. Yalnızca kendi derlediğin veya kaynağına güvendiğin kodu çalıştır.",node(selected)->name);
    confirm_action("Program çalıştırılsın mı?",message,"Çalıştır",selected,execute);
}
void studio_begin(int arg){
    if(external){toast(S_INFO,"Başka bir program için önce çalışanı durdur.");return;}
    records=false;
    selected=program_file(arg)?arg:-1;
    first=0;shown=4;
    int pos=find_index(library());first=max(0,pos-shown+1);
}
static void running(Rect r){
    int by=r.y+22;
    symbol(S_CODE,r.x+18,by-10,20,th.subtle);
    trunc_text(r.x+48,by,r.w-334,B14,th.ink,running_name);
    endtext(right(r)-158,by,M13,th.subtle,"Kullanıcı modu");
    btn(box(right(r)-146,r.y+5,132,34),STOP,0,"Durdur",S_STOP,false,false);
    Rect b=box(r.x,r.y+45,r.w,r.h-45);
    if(studio.task.error){
        center(cx(b),cy(b)-38,B20,th.ink,"Program durduruldu");
        center(cx(b),cy(b),M15,th.subtle,studio.task.error);
        btn(box(cx(b)-78,cy(b)+37,156,39),STOP,0,"Kitaplığa dön",S_LEFT,true,false);
    }else draw(&studio,b);
}
void studio_draw(Rect r){
    if(external){running(r);return;}
    if(records){records_draw(r);return;}
    int n=library();
    int swidth=clamp(r.w*34/100,218,318);
    window_paper(r,swidth);
    Rect side=box(r.x,r.y,swidth,r.h);
    rounded(side,14,th.sidebar,65);
    fill(box(side.x,side.y,side.w,20),th.sidebar,65);
    fill(box(right(side)-16,side.y,16,side.h),th.sidebar,65);
    text(r.x+21,r.y+32,B18,th.ink,"Programlar");
    shown=max(1,(r.h-129)/60);first=clamp(first,0,max(0,n-shown));
    for(int i=first;i<n&&i<first+shown;i++){
        int id=packages[i];
        Rect row=box(r.x+10,r.y+58+(i-first)*60,side.w-21,55);
        if(id==selected||is_hot(PACKAGE,id))rounded(row,12,id==selected?th.selected:th.hover,255);
        app_icon(package_icon(id),row.x+9,cy(row)-18,36);
        trunc_text(row.x+55,cy(row)-9,row.w-63,B14,th.ink,display_name(id));
        text(row.x+55,cy(row)+11,M12,th.subtle,id<0?"Pruva ile geldi":"İçe aktarıldı");
        hit(row,PACKAGE,id);
    }
    if(n>shown){
        int size=r.h-135,h=max(20,size*shown/n);
        rounded(box(right(side)-7,r.y+58+(size-h)*first/(n-shown),4,h),2,th.faint,166);
    }
    btn(box(r.x+15,bottom(r)-58,swidth-30,39),ADD,0,"PVA içe aktar",S_DOWNLOAD,false,false);
    int w=min(545,r.w-swidth-48),x=cx(r)+swidth/2-w/2;
    int h=min(r.h,449),y=cy(r)-h/2;
    bool own=selected>=0;
    app_icon(package_icon(selected),x,y+26,65);
    trunc_text(x+81,y+46,w-85,B22,th.ink,display_name(selected));
    text(x+82,y+75,M14,th.subtle,"PVA 1    ·    x86-64");
    int yy=y+116;
    if(own){
        fingerprint(selected);
        char size[48];size_str(size,sizeof size,node(selected)->len);
        text(x,yy,B14,th.ink,"SHA-256");endtext(x+w,yy,M13,th.subtle,size);
        Rect p=box(x,yy+17,w,64);card(p,12);
        text(x+16,yy+38,CODE15,th.ink,hash_a);
        text(x+16,yy+60,CODE15,th.ink,hash_b);
        paragraph(x,yy+107,w,R14,th.subtle,21,"Bu program imzasız. Çalıştırmadan önce özeti güvendiğin bir kaynaktan doğrula.");
    }else{
        text(x,yy,B15,th.ink,selected==-1?"Güneş sistemini keşfet":"Taneciklerle deney yap");
        paragraph(x,yy+30,w,R15,th.subtle,22,selected==-1?
            "Bir gezegen seç ve yörüngesini izle. Zamanı hızlandırıp yavaşlatarak dönüş sürelerini karşılaştır.":
            "Kum, su, taş ve bitkilerle bir manzara oluştur. Malzemelerin yerçekimiyle nasıl hareket ettiğini incele.");
        if(h>388){
            symbol(S_CODE,x,yy+112,19,th.subtle);
            trunc_text(x+29,yy+122,w-34,M13,th.subtle,selected==-1?"Kaynak dosyası   /   user/orbit.c":"Kaynak dosyası   /   user/sand.c");
        }
    }
    if(h>397){
        fill(box(x,y+h-125,w,1),th.line,217);
        symbol(S_CHIP,x,y+h-108,20,th.subtle);
        trunc_text(x+28,y+h-98,w-32,M13,th.subtle,"Kullanıcı modu    ·    Ayrı bellek alanı");
    }
    btn(box(x,y+h-67,min(166,w/2-4),43),RUN,0,own?"Çalıştır…":"Programı aç",S_PLAY,true,false);
    btn(box(x+w-min(161,w/2-4),y+h-67,min(161,w/2-4),43),RECORDS,0,"Kayıtlar",S_DISK,false,false);
}
void studio_event(Event e,Hit h){
    if(external){
        if((e.type==EV_RELEASE&&e.button==1&&h.action==STOP)||(e.type==EV_KEY&&e.key==KEY_ESC)){
            user_close(APP_STUDIO);dirty=true;return;
        }
        if(!studio.task.error)input(&studio,e,h);
        return;
    }
    if(records){records_input(e,h);return;}
    if((e.type==EV_KEY&&e.key==KEY_K&&(e.mods&MOD_CTRL))||
       (e.type==EV_RELEASE&&e.button==1&&h.action==RECORDS)){records_open();return;}
    if(e.type==EV_SCROLL){first+=e.scroll;dirty=true;}
    if(e.type==EV_KEY){
        int count=library(),pos=find_index(count);
        if(e.key==KEY_UP)pos--;
        if(e.key==KEY_DOWN)pos++;
        if(e.key==KEY_HOME)pos=0;
        if(e.key==KEY_END)pos=count-1;
        pos=clamp(pos,0,count-1);
        first=clamp(first,pos-shown+1,pos);selected=packages[pos];dirty=true;
        if(e.key==KEY_ENTER)ask_run();
        if(e.key==KEY_O)launch(APP_TRANSFER,-1);
    }
    if(e.type!=EV_RELEASE||e.button!=1)return;
    if(h.action==RUN)ask_run();
    if(h.action==ADD)launch(APP_TRANSFER,-1);
    if(h.action==PACKAGE)selected=h.index;
    dirty=true;
}
