"""Produce the local Turkish handbook for the optical disc and Sayfa.
The bundled manual/*.jpg files are QEMU screenshots taken inside Pruva."""
from pathlib import Path
from reportlab import rl_config
from reportlab.pdfgen.canvas import Canvas
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.lib.colors import HexColor
from reportlab.lib.utils import ImageReader
from PIL import Image
import io,sys
rl_config.useA85=0
ROOT=Path(__file__).resolve().parents[1]
MEDIA=ROOT/'media'
for name,file in [('Body','DejaVuSans.ttf'),('Title','DejaVuSans-Bold.ttf')]:
    pdfmetrics.registerFont(TTFont(name,str(MEDIA/'fonts'/file)))
dest=Path(sys.argv[1]) if len(sys.argv)>1 else ROOT/'output/pdf/Pruva-Ilk-Adimlar.pdf'
dest.parent.mkdir(parents=True,exist_ok=True)
W,H=720,450
c=Canvas(str(dest),pagesize=(W,H),pageCompression=1,invariant=True,pdfVersion=(1,7))
c.setTitle("Pruva · İlk adımlar")
c.setAuthor("Pruva")
c.setSubject("Masaüstü, kurulum, dosyalar, belgeler ve kurtarma")
ink='#0B2031'; teal='#006656'; blue='#0D5479'; grey='#3C5263'; link='#98F7E3'; white='#FFFFFF'
def line(x,y,u,v,col):
    c.setLineWidth(.75);c.setStrokeColor(HexColor(col));c.line(x,y,u,v)
def text(x,y,s,size=12,col=ink,font='Body',end=False):
    c.setFillColor(HexColor(col));c.setFont(font,size)
    (c.drawRightString if end else c.drawString)(x,y,s)
def paragraph(x,y,s,w,size=12,leading=16.1,col=grey,font='Body'):
    items=s.split(' ');row=''
    for t in items:
        b=(row+' '+t).strip()
        if pdfmetrics.stringWidth(b,font,size)>w:
            assert row
            text(x,y,row,size,col,font);y-=leading
            row=t
        else:row=b
    if row:text(x,y,row,size,col,font);y-=leading
    return y
def logo(x,y,h,col):
    c.saveState();c.translate(x,y+h);c.scale(h/96,-h/96);c.setFillColor(HexColor(col))
    p=c.beginPath();p.moveTo(45,10);p.curveTo(42,38,27,52,11,65);p.curveTo(28,59,35,61,47,62)
    p.lineTo(56,10);p.curveTo(54,4,49,5,45,10);p.close()
    p.moveTo(60,18);p.lineTo(54,63);p.curveTo(71,62,77,65,86,69);p.curveTo(74,53,67,34,60,18);p.close()
    p.moveTo(8,73);p.curveTo(30,62,44,68,55,71);p.curveTo(71,77,80,75,89,74)
    p.curveTo(68,92,54,87,43,84);p.curveTo(24,77,18,74,8,73);p.close()
    c.drawPath(p,fill=1,stroke=0);c.restoreState()
def cover():
    image=Image.open(MEDIA/'Pruva.png').convert('RGB')
    image.thumbnail((1250,782),Image.Resampling.LANCZOS)
    encoded=io.BytesIO();image.save(encoded,'JPEG',quality=87);encoded.seek(0)
    c.drawImage(ImageReader(encoded),0,0,width=W,height=H)
    logo(37,372,39,white);text(87,382,'Pruva',20,white,'Title')
    text(45,244,'KULLANIM KILAVUZU',11,link,'Title')
    text(40,179,'İlk adımlar',46,white,'Title')
    text(44,141,'Kurulumdan günlük kullanıma',16,white)
    text(44,117,'Pruva masaüstünü keşfet.',16,white)
    line(44,66,303,66,'#4A6977');text(44,40,'2026.12     /     x86-64',11,'#D5EAF9')
    c.showPage()
pages=[
 ('Başlangıç','Sanal makinede ilk açılış','Karsilama',
  'Enter ile açılan oturum bellekte çalışır. Kapatmadan önce saklamak istediğin dosyaları dışa aktar.',
  [('Makineyi hazırla','64 bit bir sanal makineye 512 MiB veya daha fazla RAM ayır. Standart VGA seç ve Pruva ISO’sunu bağla.'),
   ('Kurulum için F2’ye bas','Yeni, tamamen boş bir SATA disk ekle. 512 MiB yeterlidir. Modeli ve kapasiteyi kontrol et. Kurulum diske bölüm tablosu yazar.'),
   ('Diskten başlat','Kurulum tamamlanınca makineyi kapat. ISO’yu çıkar ve kurduğun diskten aç.')]),
 ('Masaüstü','Uygulamalar ve pencereler','Bildirimler',
  'Win + B bildirim geçmişini açar. Win + A ile ses, parlaklık ve klavye gibi hızlı ayarlara ulaşabilirsin.',
  [('Uygulamayı bul','Ctrl + Boşluk ile aramayı aç. Uygulama veya dosya adını yazıp Enter’a bas.'),
   ('Yan yana çalış','Win + Sol ve Win + Sağ pencereyi ekranın ilgili kenarına taşır. Alt + Tab açık pencereler arasında geçiş yapar.'),
   ('Üç masa arasında geç','Win + Tab ile masaları gör. Win + Ctrl ile birlikte Sol veya Sağ oka basarak masa değiştir.')]),
 ('Görünüm','Simgeleri ve camı ayarla','Cam',
  'Simge stili ile pencere görünümü bağımsızdır. Örneğin açık temada siyah simgeler seçebilirsin.',
  [('Dört simge stili','Win + Shift + I ile Simgeler ve cam bölümünü aç. Renkli, Siyah, Beyaz ve Şeffaf seçeneklerini karşılaştır.'),
   ('Yüzeyleri değiştir','Berrak arka planı daha çok gösterir. Buzlu, arka plandaki ayrıntıları yumuşatır. Opak, saydamlığı kapatır.'),
   ('Okunabilirliği artır','Ayarlar’da Ekran’ı aç. Ölçeği, imleç boyutunu ve yüksek karşıtlığı ayarla.')]),
 ('Dosyalar','Klasörler ve sekmeler','Sekmeler',
  'Bir dosyayı sekmeye ya da klasöre sürükleyerek taşı. Kopyalamak için sürüklerken Ctrl tuşunu basılı tut.',
  [('Konuma git','Win + E ile Dosyalar’ı aç. Ctrl + L ile yol yaz, Tab ile adı tamamla. Ctrl + Shift + C seçtiğin öğenin yolunu kopyalar.'),
   ('Sekmeleri yönet','Ctrl + T yeni sekme açar. Ctrl + Tab sekme değiştirir. Ctrl + W kapatır. Son sekmeyi geri açmak için Ctrl + Shift + T kullan.'),
   ('Silinen öğeyi bul','Delete ile kaldırdığın dosyayı Çöp Kutusu’ndan geri yükleyebilirsin.')]),
 ('Aktarım','Dosyayı başka sisteme taşı','Paylasim',
  'PRUVAPAY bölümü şifrelenmez. Dışa aktarılan dosya adlarını ve içeriklerini diğer sistemler okuyabilir.',
  [('Kaynağı seç','FAT16 veya FAT32 bir USB belleği bağla. Aktarım’da F5 ile yenile, Tab ile sürücü değiştir. Pruva harici belleği yalnızca okur.'),
   ('Dosyayı al','Oklarla bir dosya seç. Enter içeri alır, Backspace üst klasöre döner.'),
   ('Kopya çıkar','Kurulmuş sistemde Dışa aktar bölümünü aç. Dosyayı seç ve kopyalamayı onayla. Hedefteki eski kopyalar korunur.')]),
 ('Belgeler','PDF oluştur ve oku','Belgeler',
  'Notlar’da Ctrl + F ile metin ara. Ctrl + H ile tek bir eşleşmeyi veya tüm eşleşmeleri değiştirebilirsin.',
  [('PDF olarak kaydet','Notlar, Tablolar veya Galeri’de açık belgenin PDF kopyasını oluşturmak için Ctrl + P kullan. Kopya Belgeler’e kaydedilir.'),
   ('Sayfa’da gezin','Sol ve Sağ oklarla sayfa değiştir. Ctrl + G ile sayfa numarası gir. Ctrl + F açık sayfada arar.'),
   ('Metni al','Metni sürükleyerek seç ve Ctrl + C ile kopyala. Taranmış görüntülerden yazı tanıma yapılmaz.')]),
 ('Görüntü ve ses','Filmden kare kaydet','Perde',
  'Perde, MJPEG veya sıkıştırılmamış RGB görüntü içeren AVI dosyalarını açar. Video sesi için PCM gerekir.',
  [('Bir film seç','Aramada Perde yaz. Ufuk’u oynatabilir veya Aktarım’dan bir AVI dosyası alabilirsin.'),
   ('Oynatmayı yönet','Boşluk duraklatır veya sürdürür. Sol ve Sağ oklar beş saniye atlar. F11 tam ekranı açar. Esc pencereye döner.'),
   ('Kareyi yakala','Ctrl ile birlikte Sol veya Sağ oka basarak kare kare ilerle. Ctrl + S görüntüyü Resimler’e BMP olarak kaydeder.')]),
 ('Bakım','Verilerini koru','Kurtarma',
  'Kurtarma yalnızca sistem kopyalarını denetler. Kişisel belgelerin için başka bir ortamda ayrıca yedek tut.',
  [('Kurulumda parola ekle','Profil ekranında F5 ile en az 12 karakterlik bir parola oluştur. Parolanı kaybedersen şifreli veriler kurtarılamaz.'),
   ('Oturumu kilitle','Win + L ekranı kilitler. Parolasız bir oturuma Enter ile dönülür. Çalışan sistemdeki veriler bellekte kalır.'),
   ('Sistemi denetle','Başlangıçta F8 ile Kurtarma’yı aç. Disk kimliğini doğrula. Tek kopya bozulduysa sağlam kopyadan onarabilirsin.')])]
def leaf(n,p):
    label,title,image,caption,items=p
    logo(35,397,25,teal);text(67,404,'Pruva',13,ink,'Title')
    text(681,405,label.upper().replace('İ','İ'),10,teal,'Title',True)
    line(38,384,682,384,'#B8C9D2')
    text(36,338,title,26,ink,'Title')
    c.drawImage(str(MEDIA/'manual'/(image+'.jpg')),38,95,width=360,height=225)
    base=paragraph(38,73,caption,360,10.6,14.3,grey)
    y=306
    for i,(header,para) in enumerate(items):
        text(425,y,header,12.3,teal,'Title')
        y=paragraph(425,y-20,para,257,11.4,15.35,ink)-16
    line(38,35,682,35,'#B8C9D2')
    text(38,15,'İlk adımlar     /     Pruva 2026.12',9.3,grey)
    text(682,15,f'{n:02}     /     {len(pages)+1:02}',9.6,grey,'Title',True)
    print(n,label,'caption',round(base,1),'last line',round(y+31.35,1))
    c.showPage()
cover()
for i,page in enumerate(pages,2):leaf(i,page)
c.save()
