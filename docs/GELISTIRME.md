# Derleme ve sanal makine

## Hazır geliştirme ortamı

Docker ve Bash bulunan x86-64 bir ana makinede yalnızca depoyu klonlamak yeterlidir. Proje kökünde çalıştır.

~~~sh
tools/dev
tools/dev make check check-hid
tools/dev python3 tests/machine.py
tools/dev python3 tests/install.py sata
~~~

İlk çalıştırma sabit kimlikli Debian 13 görüntüsünü ve imzalı paket dizinlerinden derleme araçlarını indirir. Sonraki çalışmalarda yerel Docker önbelleği kullanılır. QEMU yazılım emülasyonu ile çalıştığı için ayrıcalıklı konteyner veya KVM aygıtı gerekmez.

- `tools/dev` komutu varsayılan olarak `make -j4` çalıştırır. `tools/dev bash` geçici bir kabuk açar.
- `tools/dev --full make check-office check-agenda` ek belge, takvim ve medya test araçlarını içeren daha geniş ortamı oluşturur.
- Kaynak klasörleri salt okunur, `out/` ve `.work/` yazılabilir bağlanır. Kullanıcının Git ayarları, erişim bilgileri ve fiziksel diskleri bağlanmaz. Derleme görüntüsü oluşturulurken Docker'a proje dosyaları gönderilmez.
- Komutlar bir dış ağ bağlantısı olmadan çalışır. Yerel HTTP denemeleri aynı ortamın geri döngü adresini kullanır. Değişiklik yapmak için kodu dışarıdaki editöründe düzenle.
- Ana sistemde ve Docker'da farklı derleyici sürümleri kullanıyorsan aynı `out/` klasörünü karıştırma. Yeni bir klon ile başla veya yalnızca yeniden üretilebilir derleme çıktılarını temizledikten sonra devam et. Görüntü kimliği sabit olsa da Debian güncelleme paketleri değişebilir.

## Ana makine

Derlemeyi x86-64 üzerinde, GNU araçlarına sahip bir ortamda yap. Debian 13 bu iş için denenmiş bir örnektir. Oluşan sistem, kendi çekirdeği ile açılır. Derleme makinesinin çekirdeği veya çalışma zamanı kitaplıkları görüntüye eklenmez.

Debian 13 üzerinde paket kurma yetkin varsa gerekli paketler aşağıdaki gibidir.

~~~sh
sudo apt-get update
sudo apt-get install build-essential binutils nasm xorriso python3 python3-pil \
  librsvg2-2 libgdk-pixbuf-2.0-0 qemu-system-x86 qemu-utils ovmf \
  mtools dosfstools exfatprogs
~~~

- GNU Make 4.3 veya daha yeni sürüm, GNU ld içinde `i386pep` hedefi ve GCC x86-64 gerekir. `ld -V` komutu desteklenen hedefleri listeler.
- Python betikleri `Pillow` kullanır. SVG simgeler `librsvg` ve `GdkPixbuf` ile derleme sırasında rasterleştirilir. Yazı tipleri ve örnek medya depodadır.
- Bu aktarımda GCC 14.2, GNU binutils 2.44, Make 4.4.1, NASM 2.16.03, Python 3.12, Pillow 13 ve QEMU 10.0.13 kullanıldı. Farklı araç sürümleri aynı işlevi sağlayıp farklı ikili çıktı üretebilir.
- Testlerde TCG yazılım öykünmesi kullanılır. KVM ve grafik masaüstü gerekmez. UEFI için `OVMF_CODE_4M.fd` ile `OVMF_VARS_4M.fd` dosyalarının bulunduğu dizini `OVMF` değişkenine verebilirsin. Varsayılan `/usr/share/OVMF`. QEMU donanım yazılımı dosyaları standart konumdaysa `PRDATA` tanımlanmamalı.
- Test yollarını kısa tut. QMP, uzunluğu sınırlı Unix soket yolları kullanır. Geniş test kümesi geçici disklerle birkaç GiB alan kullanabilir.

## Tekrarlanabilir kontrol

Komutları depo kökünden çalıştır. İlk üçü derleme ve ana makine testleridir. Sonrakiler Pruva’yı gerçek QEMU emülasyonu altında çalıştırır.

~~~sh
make -j4
make check check-hid
make check-volume
python3 tests/media.py
python3 tests/machine.py
python3 tests/install.py sata
python3 tests/forms.py
~~~

`tests/media.py` GPT kopyalarını, FAT dosya sistemlerini, El Torito yapısını ve bozuk çekirdek reddini denetler. `tests/machine.py` ISO ve USB görüntüsünü BIOS ve UEFI ile açar. `tests/install.py sata` kendi geçici diskini sıfırdan oluşturur, kurulum arayüzünü kullanır ve ISO olmadan soğuk açılışı doğrular. `tests/forms.py` yerel HTTP sunucusuyla Türkçe GET sorgusunu ve iptal işlemini sınar.

Testlerin geçici alanı `.work/` dizinidir. Kurulum testleri aynı isimli test diskini tekrar oluşturur. Önemli veri veya kalıcı kullanıcı diski bu dizinde tutulmamalı. Fiziksel sürücü yolları kullanma.

Ek testler için örnekler aşağıda.

~~~sh
make layouts check-office check-publish check-blocks check-packing check-agenda
python3 tests/install.py ide nvme virtio virtio1
python3 tests/install.py sata512e ide512e
python3 tests/native_disk.py
python3 tests/care.py sata nvme4k
python3 tests/downloads.py
python3 tests/downloads.py --trusted
python3 tests/channels.py
python3 tests/channels.py --trusted
python3 tests/hid_vm.py --all
python3 tests/keyburst.py --all
python3 tests/classic.py
python3 tests/companion.py
python3 tests/blocks.py --vm
python3 tests/exfat.py --native4k
python3 tests/writer.py
python3 tests/workbook.py
python3 tests/recorder.py
~~~

`tests/native_disk.py` sıfırdan iki 384 MiB sanal diske kurar. QEMU cihazları, NVMe ve modern VirtIO üzerinden doğrudan 4096 baytlık mantıksal sektör sunar. Üst ve alt GPT tablolarını bağımsız olarak okur, FAT bölümlerini standart araçlarla denetler ve dışa aktarma ile onarımı dener. `tests/install.py sata512e ide512e` mantıksal 512, fiziksel 4096 baytlık aygıtlarla çalışır. QEMU’nun IDE aygıtı yerel 4096 baytlık mantıksal sektör sunmaz. ATA IDENTIFY ayrıştırıcısı için `make check-blocks` kullanılır.

### Klavye ve USB

`make check-hid` HID raporlarını ve farklı USB hızlarının aynı zamanlama listesinde birlikte bulunmasını denetler. `python3 tests/keyburst.py --all` BIOS ve UEFI ile xHCI, EHCI, OHCI ve UHCI sanal denetleyicilerini PS/2 kapalıyken sınar. Notlar içine Türkçe karakterler, yeni satır ve tekrarlanan tuşlar gönderir. Kaydedileni PRUVAPAY üzerinden dışarı aktarır ve ana makinede mtools ile bayt bayt karşılaştırır. Dört sanal makineyi birlikte çalıştırmak için `--jobs 4`, tek bir denetleyici için örneğin `--bus ehci` kullanılabilir. `--bus ps2` ayrı bir karşılaştırmadır. TCG aşırı yoğunken ana makineden gelen tuşların zamanlaması da etkilenebilir. Mevcut bir kurulum yalnızca aynı yazılım sürümü için `--reuse` ile kullanılır.

### Pusula indirmeleri

Küçük dosyalar bellekte hazırlanır. Kurulu bir PruvaStore profili varken, kimlik kodlamalı HTTP 200 yanıtının Content-Length değeri 8 MiB üzerinde ve en çok 512 MiB ise Pusula aynı istekte onay bekler. Ctrl + S ile adı seçip onayla. Bekleme süresi iki dakikadır. Diskte yeterli kesintisiz alan olmalıdır. Çalıştırılabilir içerik otomatik olarak açılmaz. Parçalı HTTP kodlaması veya gzip kullanılan dosyalar için 8 MiB sınırı geçerlidir. İptal edilen dosyalar listede görünmez. Daha önce yazılan ve artık ayrılmamış disk bloklarının fiziksel olarak silinmesi garanti edilmez.

Altı sekme kendi DNS, TCP ve gerekiyorsa TLS durumlarını taşır. Bir sekmede bekleyen indirme onayı diğer sayfaların gelmesini engellemez. Sekme kapatıldığında yalnızca onun isteği iptal edilir. Aynı anda bir büyük dosya diske aktarılabilir. Bir başka büyük dosya için sunucunun açık tuttuğu bağlantıda, onay süresi dolana kadar beklenebilir.

Adres alanı seçili değilken Boşluk, indirmeyi geçici olarak duraklatır veya sürdürür. Tek bir GET isteğinin TCP penceresi kullanılır. Ayrı bir Range isteği yapılmaz. Duraklatma sınırı iki dakika, aktarımın toplam üst sınırı otuz dakikadır. Sunucu bağlantıyı keserse dosyayı tekrar başlatmak gerekir. İndirme sekmesinde Esc, sekmenin kapatılması veya başka bir adrese gidilmesi o sekmedeki aktarımı iptal eder.

`tests/channels.py` önce altı eşzamanlı bağlantıyı bekletir, birini kapatıp yerine başka bir sekme açar, kalan yanıtları farklı sırada bitirir ve ağ kesintisi uygular. `tests/downloads.py` başka bir indirme teklifini kapatmayı, duraklatma sırasında tüm diskin sabit kaldığını, başka sayfa okumayı ve yeniden açılıştan sonra dosyanın SHA-256 özetini denetler.

Her iki test de yerel bir sunucu kullanır. `--trusted` yalnızca geçici bir kopyaya ayrı bir test kökü ekler. Bu seçenek Python cryptography gerektirir. Üretilen sertifikaları, test medyasını veya özel anahtarı paylaşma. Günlük dağıtım için varsayılan `out/` çıktısını kullan.

### PruvaFS denetimi

Kurulu bir profilde **Ayarlar → Depolama → Alanı yönet** yolunu izle. Ayarlar açıkken `6`, ardından `F7` de aynı ekranı açar. Açılışta bekleyen belgeler kaydedilir. `F5` kayıtlı profili salt okunur denetler. Ekranda büyük dosyalar için halen ayrılmış alan, hemen kullanılabilecek alan ve en büyük kesintisiz alan ayrı hesaplanır. `F6` düzenleme planını açar. İkinci kaydın yenilenmesi için Boşluk ile açık onay ve ardından Enter gerekir. Düzenleme bütünlüğü doğrulanan verileri boş bloklara kopyalar. Dosyalar ve ortak kopyaları tek kayıtla güncellenir. Ardından ikinci kopya yenilenir. Durdurma, doğrulanmış bir kaydı geri almaz. Bu işlev profilin içeriğini denetler. EFI ve sistem kopyaları için Kurtarma, bağımsız bir arşiv için Yedek kullanılır.

- `make check-packing` iki kayıt, ortak dosyalar, dolu alan ve kopyalama hedeflerini bağımsız bir blok haritasıyla karşılaştırır.
- `make check-volume` veri, üst bilgi ve yazma hatalarını, iki kaydın ayrı ayrı kesilmesini, iptali ve soğuk açılışı RAM disklerde sınar.
- `tests/care.py` yalnızca geçici diske kurar. USB örnekleri, kalıcı silme, hasarlı dosya ve onay denemeleri, önceki ve sonraki alan hesabı, iki dosyanın bağımsız SHA-256 karşılaştırması bu sınamanın parçalarıdır. Uygun bir önceki test kurulumu varsa `--reuse` takısı kullanılabilir.

Bazı testler ana sistemde ilave araçlar ister. Bunlar arasında FFmpeg, ALSA geliştirme başlıkları, Poppler, Python için numpy, cryptography, icalendar, openpyxl, xlsxwriter, python-docx, PyMuPDF, pypdf, fonttools ve reportlab yer alır. Ayrıntılar her testin başında bulunur. `tests/net.py --trusted` ayrı bir geçici test kökü oluşturur. Bu kökü dağıtım görüntüsüne veya depoya ekleme.

## Çevrimdışı devir

Git ve Python 3 bulunan ana makinede, tam geçmişi olan temiz bir `main` dalında `tools/devir` çalıştır. Komut `out/Pruva-Devam-<commit>.zip` oluşturur. İstersen yeni bir ZIP yolu belirtebilirsin. Paket içine son kaynağın yanı sıra `main` geçmişi, bu geçmişe ait `vm-*` etiketleri ve kullanım notu yazılır. Betik paketten yeni bir klon alır, `git fsck --strict --full` çalıştırır ve kaydedilen commit’i karşılaştırır. Çıktının SHA-256 özeti terminale yazılır.

Bu komut GitHub’a bağlanmaz, kendi başına commit veya push yapmaz. Paket tüm ana dal geçmişini içerdiği için özel tut. Henüz ana dala girmemiş çalışma dallarını korumak için ayrıca GitHub’a gönder ve uzak commit’i doğrula. Kullanıcı verilerini, erişim bilgilerini ve sanal diskleri Git'e ekleme.

## Dosya düzeni

| Konum | İşlev |
| --- | --- |
| `boot/` | BIOS aşamaları, UEFI PE uygulaması, çekirdek başlatma ve kesmeler |
| `kernel/`, `include/` | Bellek, zamanlama, görevler, veri biçimleri ve ortak arayüzler |
| `drivers/` | Depolama, PCI, USB, giriş, ses, ağ ve VirtIO |
| `disk/`, `installer/` | GPT, FAT, PruvaFS, yedekleme, güncelleme ve kurulum ekranları |
| `ui/`, `apps/` | Grafik, pencere yönetimi, ayarlar ve masaüstü uygulamaları |
| `user/`, `sdk/` | Kullanıcı kipindeki programlar, işçiler ve PVA arayüzü |
| `net/`, `office/`, `paper/` | Web okuyucu, belge biçimleri ve PDF |
| `media/`, `scripts/`, `third_party/` | Kaynak görseller, üretim araçları ve bağımlılıklar |
| `tests/` | Ana makine ve QEMU regresyon testleri |

## Sanal diske yazmadan açma

~~~sh
qemu-system-x86_64 -accel tcg -cpu max -m 512 -vga std -nic none \
  -device qemu-xhci,id=x -device usb-kbd,bus=x.0 -device usb-tablet,bus=x.0 \
  -cdrom out/Pruva.iso -boot order=d
~~~

Bu komutta kurulum hedefi yoktur. Karşılama ekranında Enter ile bellekte masaüstüne geçilir. İnceleme için ekran görüntüleri ve seri günlükler test başına ayrı `.work/` alt dizinlerine yazılır.
