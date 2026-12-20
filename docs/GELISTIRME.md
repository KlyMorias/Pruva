# Derleme ve sanal makine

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
make layouts check-office check-publish check-blocks check-agenda
python3 tests/install.py ide nvme virtio virtio1
python3 tests/hid_vm.py --all
python3 tests/blocks.py --vm
python3 tests/exfat.py --native4k
python3 tests/writer.py
python3 tests/workbook.py
python3 tests/recorder.py
~~~

Bazı testler ana sistemde ilave araçlar ister. Bunlar arasında FFmpeg, ALSA geliştirme başlıkları, Poppler, Python için numpy, cryptography, icalendar, openpyxl, xlsxwriter, python-docx, PyMuPDF, pypdf, fonttools ve reportlab yer alır. Ayrıntılar her testin başında bulunur. `tests/net.py --trusted` ayrı bir geçici test kökü oluşturur. Bu kökü dağıtım görüntüsüne veya depoya ekleme.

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
