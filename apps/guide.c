#include "apps.h"
enum { PAGE=1,OPEN_APP,SCROLL };
typedef struct {const char *title,*description;int action;} Topic;
typedef struct {const char *name,*title;int icon;Topic topics[4];} Chapter;
static const Chapter chapters[]={
    {"Başlangıç","Pruva’ya hoş geldin",S_HOME,{
        {"İlk adım","Alttaki dört kareye tıkla ya da Ctrl + Boşluk’a bas. Uygulama veya dosya adını yaz, Enter ile aç.",-1},
        {"Alanını düzenle","Üst çubuktaki kaydırıcı simgesi temayı, sesi ve parlaklığı denetler. Ayarlar’da duvar kâğıdını ve vurgu rengini değiştirebilirsin.",APP_SETTINGS},
        {"İki pencereyi yan yana kullan","Pencerenin başlığını ekranın sol veya sağ kenarına sürükle. Başlığa çift tıklamak pencereyi büyütür.",APP_FILES},
        {"Deneme ve kurulum","Deneme sırasında dosyaların bellekte kalır. Kalıcı bir masaüstü için soldaki Kurulum bölümüne bak.",-1}
    }},
    {"Dosyalar","Dosyalarını yönet",S_FOLDER,{
        {"Klasör oluştur","Dosyalar’da bir klasör seç. Ctrl + Shift + N yeni klasör, Ctrl + N yeni not oluşturur. F2 ile adı değiştirebilirsin.",APP_FILES},
        {"Yaz ve geri al","Notlar otomatik kaydeder. Ctrl + S hemen kaydeder. Ctrl + Z geri alır, Ctrl + Y işlemi yineler. Her not en fazla 32 KiB olabilir.",APP_NOTES},
        {"Taşı ve geri yükle","Öğeyi seç, Ctrl + X’e bas, hedef klasörde Ctrl + V kullan. Delete öğeyi Çöp Kutusu’na taşır. Orada geri yükleyebilirsin.",APP_FILES},
        {"Depolama","Profil başına 504 öğe ve 15 MiB yerel alan var. Ayarlar → Depolama → Alanı yönet ile büyük dosya alanını denetleyebilirsin.",APP_SETTINGS}
    }},
    {"Üretim","Çiz, dinle ve oyna",S_PALETTE,{
        {"Çizim","Tab ile araçları aç. Ctrl + V ile görsel yapıştır. C kırpar, X mozaik yapar. Ctrl + Shift + S ile PNG veya BMP kaydet.",APP_PAINT},
        {"Galeri","Resimler’i aç, oklarla ileri ve geri git. Kendi çizimini duvar kâğıdı olarak da seçebilirsin.",APP_PHOTOS},
        {"Müzik","Izgaradaki hücrelere tıkla, Boşluk ile melodiyi çal. 1–8 tuşlarıyla notaları duyabilir, Ctrl + S ile MIDI kaydedebilirsin.",APP_MUSIC},
        {"Dalga","WAV ses dosyası çal. Boşluk duraklatır, sol ve sağ oklar konumu, yukarı ve aşağı oklar sesi ayarlar. R ile yineleyebilirsin.",APP_PLAYER}
    }},
    {"Araçlar","Günlük araçları kullan",S_CLOCK,{
        {"Takvim","Oklarla bir gün seç. Enter ile o güne bir etkinlik yaz. Üst çubuktaki tarih de Takvim’i açar.",APP_CALENDAR},
        {"Saat","1, 2 ve 3 ile saat, kronometre ve sayaç arasında geç. Boşluk, zamanlayıcıyı başlatır ve durdurur.",APP_CLOCK},
        {"Hesap Makinesi","Fareyi veya klavyeyi kullan. İşlemin sonucunu Enter ile gör.",APP_CALC},
        {"Terminal","yardım yazarak komutları gör. sistem ve disk bilgileri gösterir. Dosya adlarını Tab ile tamamlayabilirsin.",APP_TERM}
    }},
    {"Keşif","Etkileşimli deneyler",S_STAR,{
        {"Yörünge","Sekiz gezegeni 1–8 ile seç. Boşluk zamanı durdurur. Yukarı ve aşağı ok, geçen süreyi değiştirir. Uzaklıklar ve boyutlar şematiktir.",APP_ORBIT},
        {"Kumsal","Malzeme seç ve sahnede sürükle. Sağ tıkla sil, tekerlekle fırça boyutunu ayarla. R başlangıç sahnesini geri getirir.",APP_SAND},
        {"Rota","Tüm adaları merkeze bağla. Taşlar tıklayınca döner. H ipucu verir, Z geri alır, R bölümü sıfırlar.",APP_GAME},
        {"Kendi uygulamanı yaz","SDK ile derlediğin PVA dosyasını Aktarım ile al ve Atölye’de çalıştır. Yalnızca kaynağına güvendiğin programları aç.",APP_STUDIO}
    }},
    {"Kısayollar","Klavye kısayolları",S_KEYBOARD,{
        {"Sistem","Win veya Ctrl + Boşluk    Uygulama ara\nWin + A    Hızlı ayarlar     ·     Win + Boşluk    Klavye\nWin + D    Masaüstünü göster veya geri getir\nWin + Tab    Masalar    ·    Win + Ctrl + ← / →    Değiştir",-1},
        {"Pencereler","Ctrl + Shift + Esc    Sistem İzleyici\nAlt + Tab    Pencere değiştir     ·     Alt + F4    Kapat\nWin + ← / →    Kenara yasla     ·     Win + ↓    Küçült\nF11    Pencereyi büyüt veya önceki boyutuna döndür",-1},
        {"Uygulamalar","Win + E    Dosyalar     ·     Win + N    Notlar\nWin + I    Ayarlar     ·     Win + T    Terminal\nF1    Kılavuz     ·     PrtSc    Yakala     ·     Win + Shift + S    Alan seç",-1},
        {"Açılış ekranı","Enter    Dene     ·     F2    Kurulum\nF3    Klavyeyi değiştir     ·     F4    Temayı değiştir",-1}
    }},
    {"Bağlantı","Pusula ve ağ",S_GLOBE,{
        {"Kablolu bağlantı","Desteklenen ağ kartı takılıysa Pruva DHCP ile IPv4 adresi ister. QEMU’da e1000, VirtualBox’ta Intel PRO/1000 MT Masaüstü seçebilirsin.",APP_WEB},
        {"Web metinlerini oku","Ctrl + L ile bir adres yaz. Alt + Sol geri döner, Ctrl + D yer imi ekler. Ctrl + S kısa metinleri Notlar’a aktarır.",APP_WEB},
        {"Kapsam","Ctrl + I ile aynı sitedeki görselleri yükle. GET aramaları için Enter ile adresi gör, Ctrl + Enter ile gönder. Betik, parola ve POST desteği yok.",-1},
        {"Gizlilik","Deneysel bir sistem kullanıyorsun. Web sayfalarına hassas bilgi girme. Terminal’de ağ komutu IP adresini ve aktarılan veri miktarını gösterir.",APP_TERM}
    }},
    {"Kurulum","Boş bir diske kur",S_DOWNLOAD,{
        {"1   Önce sanal makine","En az 512 MiB RAM ve 128 MiB ya da daha büyük, sıfırlarla dolu ayrı bir sanal disk kullan. SATA önerilir. Verilerini yedekle.",-1},
        {"2   Disk ve profil","Canlı masaüstünde Pruva’yı Kur’u aç. Hedefi kapasitesinden ve modelinden doğrula. Adını, klavyeni ve temayı seç. F5 parola ekler.",-1},
        {"3   Son denetim","Onay kutusunu işaretleyip kurulumu başlat. Tüm sektörler taranır. Veri saptanırsa kurulum durur. Yazım sırasında bilgisayarı kapatma.",-1},
        {"4   İlk açılış","Kurulum bitince bilgisayarı kapat. ISO’yu veya USB’yi çıkar. Yeni diskten açılınca dosyaların ve ayarların kalıcı olur.",APP_SETUP}
    }},
    {"Aktarım","Bilgisayarlar arasında",S_DISK,{
        {"Kaynak seç","FAT16 veya FAT32 USB belleğini doğrudan bir USB 3 bağlantısına tak. Aktarım’da F5 ile yenile, Tab ile kaynağı değiştir.",APP_TRANSFER},
        {"İçe aktar","Oklarla seç ve Enter ile kopyala. Backspace üst klasöre döner. USB sürücüsü yalnızca okur. Mevcut dosyaların korunur.",APP_TRANSFER},
        {"Türler","UTF-8 metin, PNG, BMP, WAV ve Pruva MIDI dosyalarını açabilirsin. WAV için tek veya çift kanallı, 8 ya da 16 bit PCM gerekir.",APP_FILES},
        {"Dışa aktar","Kurulu sistemde 2 tuşuyla Dışa aktar’a geç. Onayladıktan sonra PRUVAPAY bölümüne numaralı, şifresiz bir kopya yazılır.",APP_TRANSFER}
    }},
    {"Gizlilik","Parola ve ekran kilidi",S_LOCK,{
        {"Şifreli kurulum","Kişiselleştirme adımında F5 ile en az 12 karakterlik yeni bir deneme parolası belirle. RDRAND gerekir. Parola kaybolursa veriler kurtarılamaz.",-1},
        {"Kilitle ve aç","Win + L oturumu kilitler. Kilit ekranında F3 klavyeyi değiştirir. Parolasız bir profil Enter ile doğrudan açılır.",-1},
        {"Neler korunur?","Şifreli PruvaFS üzerindeki iki kullanıcı kopyası korunur. Önyükleme alanı ve PRUVAPAY şifresizdir. Ekran kilidi belleği temizlemez.",APP_SETTINGS},
        {"Sınırlar","Bu sürüm bağımsız güvenlik denetiminden geçmedi. Başka yerde kullandığın bir parolayı veya hassas verileri girme.",-1}
    }},
    {"Belgeler","Yazı, Tablolar ve Sayfa",S_PEN,{
        {"Yeni belge","Masaüstünde ya da bir klasörde sağ tıkla. Yeni belge DOCX, Yeni tablo XLSX dosyası oluşturur. Ctrl + O ile dosya açabilirsin.",APP_FILES},
        {"Yazı","Başlık için Ctrl + 1, gövde için Ctrl + 0, sayfa sonu için Ctrl + Enter kullan. Ctrl + Shift + S ile DOCX veya ODT kaydet. Ctrl + P bir PDF oluşturur.",APP_WRITER},
        {"Tablolar","Çalışma kitabından tek bir sayfa seç. Aralıkları =TOPLA(A1:A5) ile topla. Ctrl + Shift + S ile XLSX, ODS, CSV veya TSV olarak kaydet.",APP_SHEET},
        {"Dışarıdan gelen dosyalar","DOCX, ODT, XLSX ve ODS ile çalışırken asıl dosya korunur. Metin ve temel biçimler aktarılır. Görseller, makrolar ve gelişmiş düzenler taşınmaz.",-1}
    }},
    {"Sistem","Bu sürüm hakkında",S_INFO,{
        {"Bağımsız çekirdek","Pruva x86-64 için geliştirilmiş bir işletim sistemidir. Kendi önyükleyicisi, çekirdeği, dosya sistemi ve pencere yöneticisi vardır.",APP_SETTINGS},
        {"Güvenlik","Sistem uygulamaları çekirdekle aynı belleği kullanır. Şifreleme isteğe bağlıdır. Önemli veya hassas veriler için kullanma.",-1},
        {"Donanım","Görüntü UEFI GOP veya BIOS VESA ile sağlanır. Sürücü desteği sınırlıdır. Gerçek bilgisayarda donanım uyumluluğu garanti edilmez.",-1},
        {"Katkılar","Ağ için lwIP, TLS için BearSSL ve Mozilla kökleri, yazı tipleri için Inter ve DejaVu kullanılır. Lisanslar dağıtım paketindedir.",-1}
    }}
};
static int page,scroll,limit;
static void show(int i){page=clamp(i,0,COUNT(chapters)-1);scroll=0;dirty=true;}
void guide_begin(int arg){show(arg);}
static int topic_icon(int id){return id<0?I_PRUVA:apps[id].icon;}
void guide_draw(Rect r){
    const Chapter *chapter=chapters+page;
    int sidebar=r.w<716?158:179;
    window_paper(r,sidebar);
    Rect side=box(r.x,r.y,sidebar,r.h);
    rounded(side,15,th.sidebar,65);
    fill(box(side.x,side.y,side.w,20),th.sidebar,65);
    fill(box(right(side)-8,side.y,8,side.h),th.sidebar,65);
    int step=min(43,(r.h-60)/COUNT(chapters));
    text(side.x+21,side.y+25,B12,th.subtle,"KONULAR");
    for(int i=0;i<COUNT(chapters);i++){
        sidebar_row(box(side.x+9,side.y+47+i*step,side.w-18,step-3),PAGE,i,chapters[i].icon,chapters[i].name,i==page);
    }
    Rect old=clip;
    Rect view=box(right(side)+2,r.y+8,r.w-side.w-6,r.h-16);
    clip=intersect(view,clip);
    int x=view.x+22,w=view.w-44,y=view.y+11-scroll;
    if(!page){
        Rect panel=box(x,y,w,111);
        picture(panel,15,W_PRUVA);
        rounded(panel,15,0x14285c,96);
        text(x+22,y+42,H26,WHITE,chapter->title);
        text(x+22,y+76,M14,WHITE,"Masaüstünü birkaç adımda keşfet.");
        y+=129;
    }else{
        text(x,y+18,H26,th.ink,chapter->title);y+=55;
    }
    for(int i=0;i<4;i++){
        Topic t=chapter->topics[i];
        int a=t.action;
        if(a==APP_SETUP&&(payload->installed||job.phase==INST_DONE))a=-1;
        int tx=x+(a<0?0:47);
        if(a>=0){
            if(is_hot(OPEN_APP,a*4+i))rounded(box(x-8,y-4,w+16,39),10,th.hover,255);
            app_icon(topic_icon(a),x+1,y,32);
            symbol(S_RIGHT,x+w-21,y+7,18,th.subtle);
            tip(box(x-8,y-4,w+16,39),OPEN_APP,a*4+i,apps[a].name);
        }
        text(tx,y+15,B16,th.ink,t.title);
        y=paragraph(tx,y+45,w-(tx-x)-4,R14,th.subtle,22,t.description)+14;
        if(i<3)fill(box(x,y-4,w,1),th.line,183);
        y+=9;
    }
    limit=max(0,y+scroll-bottom(view));
    if(scroll>limit){scroll=limit;dirty=true;}
    if(limit){
        int h=view.h*view.h/(view.h+limit);
        rounded(box(right(view)-7,view.y+(view.h-h)*scroll/limit,5,h),3,th.faint,130);
        hit(box(right(view)-12,view.y,12,view.h),SCROLL,h);
    }
    clip=old;
}
void guide_event(Event e,Hit h){
    if(e.type==EV_RELEASE&&e.button==1){
        if(h.action==PAGE)show(h.index);
        if(h.action==OPEN_APP)launch(h.index/4,-1);
    }
    if(e.type==EV_SCROLL)scroll+=e.scroll*64;
    if((e.type==EV_PRESS||e.type==EV_MOVE)&&h.action==SCROLL)
        scroll=(e.y-h.r.y-h.index/2)*limit/max(1,h.r.h-h.index);
    if(e.type==EV_KEY){
        if(e.key>=KEY_1&&e.key<=KEY_0)show(e.key-KEY_1);
        if(e.key==KEY_UP)scroll-=43;
        if(e.key==KEY_DOWN)scroll+=43;
        if(e.key==KEY_PGUP)scroll-=245;
        if(e.key==KEY_PGDN||e.key==KEY_SPACE)scroll+=245;
        if(e.key==KEY_HOME)scroll=0;
        if(e.key==KEY_END)scroll=limit;
        if(e.key==KEY_RIGHT||e.key==KEY_TAB)show((page+1)%COUNT(chapters));
        if(e.key==KEY_LEFT)show((page+COUNT(chapters)-1)%COUNT(chapters));
    }
    scroll=clamp(scroll,0,limit);dirty=true;
}
