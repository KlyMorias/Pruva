/* Profile storage overview and explicit, cancellable maintenance. */
#include "apps.h"
#include "care.h"
#include "exchange.h"

enum Page { SPACE, CONFIRM, BUSY, RESULT };
enum { BACK=1, CHECK, ORGANIZE, ACCEPT, CONTINUE };
static enum Page view;
static StoreSpace space;
static bool consent;
static u64 last;
static const char *error;

static bool can_organize(void){return space.retained||space.moves||space.repair;}
static void leave(void){
    care_cancel();consent=false;error=NULL;dirty=true;ui_mode=MODE_DESKTOP;
}
static void overview(void){
    care_cancel();consent=false;error=NULL;dirty=true;view=SPACE;
    if(!care_space(&space)){
        leave();toast(S_WARNING,"Depolama bilgisi alınamadı. Disk kaydını kontrol et.");return;
    }
    logf_("Care: available=%lu retained=%lu largest=%lu after=%lu moves=%u\n",
        space.available,space.retained,space.largest,space.after,space.moves);
}
void care_open(void){
    if(ui_mode!=MODE_DESKTOP||!volume||fs_locked)return;
    if(transfer_busy()){toast(S_INFO,"Önce açık aktarımın bitmesini bekle.");return;}
    if(!save_changes()||fs_failed){toast(S_WARNING,"Açık dosyalar kaydedilemedi.");return;}
    video_pause();music_stop();
    ui_mode=MODE_CARE;overview();
}
void care_view_tick(void){
    if(view!=BUSY)return;
    enum CarePhase previous=care.phase;
    care_step();
    if(!care_running())view=RESULT;
    if(now-last>=84||care.phase!=previous){last=now;dirty=true;}
}
static void begin(bool pack){
    if(!care_begin(pack,consent)){
        error="İşlem başlatılamadı. Boş belleği ve kayıt durumunu kontrol et.";
        view=RESULT;return;
    }
    view=BUSY;last=now;
}
void care_input(Event e,Hit h){
    int action=0;
    if(e.type==EV_RELEASE&&e.button==1&&h.owner==OWNER_SETUP)action=h.action;
    if(e.type==EV_KEY){
        if(e.key==KEY_ESC)action=BACK;
        if(e.key==KEY_ENTER)action=view==SPACE?CHECK:CONTINUE;
        if(e.key==KEY_F5)action=CHECK;
        if(e.key==KEY_F6)action=ORGANIZE;
        if(e.key==KEY_SPACE)action=ACCEPT;
    }
    if(!action)return;
    dirty=true;
    if(action==BACK){
        if(view==SPACE)leave();
        else overview();
        return;
    }
    if(view==SPACE){
        if(action==CHECK)begin(false);
        if(action==ORGANIZE&&can_organize()){
            consent=false;view=CONFIRM;logf_("Care: confirmation\n");
        }
    }else if(view==CONFIRM){
        if(action==ACCEPT)consent=!consent;
        if(action==CONTINUE&&consent)begin(true);
    }else if(view==RESULT&&action==CONTINUE)overview();
}
static void row(Rect b,int dy,const char *label,const char *value){
    text(b.x+3,b.y+dy,M14,th.subtle,label);
    endtext(right(b)-3,b.y+dy,B14,th.ink,value);
}
static void amount(char *s,int n,u64 bytes){
    if(!bytes)strcopy(s,"0 B",n);
    else fs_size(s,n,bytes);
}
static void space_view(Rect b,int by){
    int x=b.x,y=b.y,w=b.w;
    char value[96],a[36],c[36];
    Rect graph=box(x,y,w,139);
    card(graph,18);
    text(x+20,y+28,B16,th.ink,space.capacity?"Büyük dosya alanı":"Yerel dosya alanı");
    u64 limit=space.capacity?space.capacity:FS_CAP;
    amount(value,sizeof value,limit);
    endtext(right(b)-20,y+28,B16,th.ink,value);
    Rect bar=box(x+20,y+52,w-40,11);
    u64 used=space.capacity?space.used:state.used;
    u64 held=space.retained,free=limit-held-used;
    Color previous=th.dark?0xedb974:0xb96611;
    Color available=th.dark?0x75ac9f:0x31816f;
    rounded(bar,6,available,160);
    int filled=(int)((used+held)*bar.w/limit);
    int active=(int)(used*bar.w/limit);
    if(held)rounded(box(bar.x,bar.y,min(bar.w,max(active+4,filled)),bar.h),5,previous,255);
    if(used)rounded(box(bar.x,bar.y,max(4,active),bar.h),5,th.accent,255);
    const char *labels[]={"Kullanılan","Önceki kayıtta","Kullanılabilir"};
    Color colors[]={th.accent,previous,available};
    u64 bytes[]={used,held,free};
    for(int i=0;i<3;i++){
        int left=x+24+i*((w-34)/3);
        circle(left,y+89,4,colors[i],255);
        text(left+14,y+89,M13,th.subtle,labels[i]);
        amount(value,sizeof value,bytes[i]);text(left+14,y+112,B15,th.ink,value);
    }
    amount(a,sizeof a,state.used);amount(c,sizeof c,FS_CAP);
    FMT(value,"%s / %s",a,c);
    row(b,168,"Yerel dosyalar ve uygulama verileri",value);
    if(space.capacity){
        amount(a,sizeof a,space.largest);amount(c,sizeof c,space.after);
        row(b,201,"En büyük kesintisiz boş alan",a);
        row(b,234,"Düzenleme sonrası beklenen alan",c);
    }else{
        FMT(value,"%u / %d",space.items,FS_MAX-FS_FIRST);row(b,201,"Öğe sayısı",value);
        FMT(value,"%u",space.files);row(b,234,"Dosya sayısı",value);
    }
    paragraph(x+2,y+277,w-6,R14,th.subtle,21,space.repair?
        "Profil sağlam kalan kayıttan açıldı. Denetimden sonra ikinci kopyayı yenilemek için Düzenle’yi seç.":
        space.retained?"Önceki kayıt bazı alanları koruyor. Düzenle ile mevcut dosyalarını denetleyip bu alanı yeniden kullanabilirsin.":
        space.moves?"Boş alan birkaç parçaya ayrılmış. Düzenle ile büyük dosyalar için daha geniş bir boş alan oluşturabilirsin.":
        "Denetle ile bu profilin kayıtlı dosyalarını ve klasör bilgilerini kontrol edebilirsin. Bu işlem diske yazmaz.");
    btn(box(x,by,115,42),BACK,0,"Geri",S_LEFT,false,false);
    btn(box(right(b)-343,by,165,42),CHECK,0,"Denetle   F5",S_SEARCH,true,false);
    btn(box(right(b)-167,by,167,42),ORGANIZE,0,"Düzenle   F6",S_ARROWS,false,!can_organize());
}
static void confirm_view(Rect b,int by){
    int x=b.x,y=b.y;
    text(x,y+16,B21,th.ink,"Bu profilin alanı düzenlensin mi?");
    char a[36],c[36],v[100];
    amount(a,sizeof a,space.retained);
    amount(c,sizeof c,space.relocate);
    row(b,71,"Önceki kayıttan serbest kalacak alan",a);
    FMT(v,"%s   ·   %u dosya",c,space.moves);
    row(b,109,"Yeni konuma kopyalanacak veri",v);
    fill(box(x,y+139,b.w,1),th.line,211);
    paragraph(x+2,y+168,b.w-6,R15,th.subtle,23,
        "Önce dosyalar denetlenecek. Önceki kaydın yerini güncel bir kopya alacak. Dosya adları ve içerikleri korunacak. Bu işlem bağımsız bir yedek oluşturmaz.");
    Rect check=box(x,y+262,b.w,51);
    Rect square=box(x+2,cy(check)-11,22,22);
    rounded(square,6,consent?th.accent:th.card,255);
    border(square,6,consent?th.accent:th.faint,255);
    if(consent)symbol(S_CHECK,square.x+2,square.y+2,18,WHITE);
    text(x+37,cy(check),B14,th.ink,"Önceki kaydın yenilenmesini onaylıyorum.");
    endtext(right(check)-5,cy(check),M13,th.subtle,"Boşluk");
    hit(check,ACCEPT,0);
    btn(box(x,by,127,42),BACK,0,"Vazgeç",S_LEFT,false,false);
    btn(box(right(b)-196,by,196,42),CONTINUE,0,"Alanı düzenle",S_ARROWS,true,!consent);
}
static void process(Rect b,int by){
    int y=b.y,mid=cx(b);
    const char *phase=care.phase==CARE_ROOT?"Profil kaydı okunuyor":
        care.phase==CARE_VERIFY?"Dosyalar denetleniyor":
        care.phase==CARE_REFRESH?"Kayıt yenileniyor":
        care.phase==CARE_MOVE?"Dosyalar kopyalanıyor":"Yerleşim kaydediliyor";
    symbol(S_DISK,mid-27,y+28,54,th.accent);
    center(mid,y+119,B21,th.ink,phase);
    Rect bar=box(b.x+56,y+162,b.w-112,9);
    rounded(bar,5,th.line,255);
    if(care.percent)rounded(box(bar.x,bar.y,max(8,bar.w*care.percent/100),9),5,th.accent,255);
    char line[48];FMT(line,"%%%u",care.percent);center(mid,y+202,B16,th.ink,line);
    Node *item=node(care.current);
    if(item){
        int x=max(bar.x,mid-tw(M14,item->name)/2);
        trunc_text(x,y+239,bar.w,M14,th.subtle,item->name);
    }
    center(mid,y+299,M14,th.subtle,"İşlem bitene kadar bilgisayarı açık tut.");
    btn(box(b.x,by,130,42),BACK,0,"Durdur",0,false,false);
}
static void result(Rect b,int by){
    int y=b.y,mid=cx(b);
    bool ok=!error&&care.phase==CARE_DONE;
    symbol(ok?S_CHECK:S_WARNING,mid-27,y+34,54,ok?th.good:th.bad);
    center(mid,y+131,B21,th.ink,ok?(care.pack?"Alan düzenlendi":"Profil doğrulandı"):"İşlem durduruldu");
    if(ok){
        char detail[110];
        if(care.pack)FMT(detail,"%u dosya denetlendi   ·   %u dosya taşındı",space.files,care.moved);
        else FMT(detail,"%u dosya   ·   %u klasör",space.files,space.items-space.files);
        center(mid,y+177,M14,th.subtle,detail);
        center(mid,y+218,M14,th.subtle,care.pack?"Güncel kayıt iki kopya olarak saklandı.":"Kayıtlı profil ve dosya içerikleri denetimden geçti.");
    }else{
        paragraph(b.x+38,y+183,b.w-76,R15,th.subtle,23,error?error:care.error);
        Node *item=node(care.current);
        if(item)trunc_text(b.x+38,y+264,b.w-76,B14,th.ink,item->name);
    }
    btn(box(right(b)-145,by,145,42),CONTINUE,0,"Tamam",S_CHECK,true,false);
}
void care_draw(void){
    owner=OWNER_SETUP;
    Rect p=box(sw/2-346,sh/2-264,692,528);
    panel(p,28,true);
    int x=p.x+36,y=p.y+34,by=bottom(p)-75;
    app_icon(I_DISK,x,y,54);
    text(x+70,y+12,B24,th.ink,"Depolama yönetimi");
    char info[120];FMT(info,"%s   ·   PruvaFS   ·   %s",prefs.name,volume?volume->bus:"");
    trunc_text(x+70,y+43,p.w-145,M14,th.subtle,info);
    Rect b=box(x,y+79,p.w-72,by-y-79);
    if(view==SPACE)space_view(b,by);
    if(view==CONFIRM)confirm_view(b,by);
    if(view==BUSY)process(b,by);
    if(view==RESULT)result(b,by);
}
