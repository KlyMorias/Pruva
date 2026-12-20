# Pruva

Pruva, x86-64 bilgisayarlar için Türkçe masaüstüne sahip bir işletim sistemi. C ve assembly ile yazılmış kendi çekirdeğini, BIOS ve UEFI yükleyicilerini ve aygıt sürücülerini kullanır. Linux çekirdeği veya bir Linux dağıtımı içermez.

**Başka bir oturumdan devam etmek için önce [DEVAM.md](DEVAM.md) dosyasını oku.** Derleme ve test adımları [geliştirici rehberinde](docs/GELISTIRME.md). Kullanım için [İlk Adımlar kılavuzu](media/Pruva.pdf) sistemde de bulunur.

## Ne çalışıyor?

- BIOS ve x64 UEFI ile açılan ISO ve GPT disk görüntüsü. Bellekten deneme, boş diske grafik kurulum, ikinci sistem kopyası ve kurtarma.
- PruvaFS, dosya bütünlük denetimi ve boş alanı birleştirme, kullanıcı profilleri, isteğe bağlı şifreli profil, geri yükleme, salt okunur harici USB ve kurulu diskte FAT16 paylaşım alanı.
- Pencere yönetimi, üç masa, arama, kısayollar, ekran yakalama ve pano. Cam görünümü ile siyah, beyaz, renkli veya şeffaf simgeler ayrı ayrı seçilebilir.
- Dosyalar, Notlar, Yazı, Tablolar, PDF okuyucu, çizim, galeri, takvim, terminal, ses kaydı, müzik, video ve diğer yerleşik uygulamalar.
- Pusula ile HTTP ve TLS 1.2 üzerinden basit sayfalar, altı bağımsız sekme, resimler ve onaylı aynı kaynaklı GET aramaları. Kurulu diskte uzunluğu bilinen sıkıştırmasız dosyalar için onaylı, 512 MiB’ye kadar indirmeler. Büyük bir dosya indirilirken diğer sekmeler kullanılabilir. Boşluk aktarımı duraklatır ve sürdürür. JavaScript, parola formları ve POST desteği yok.
- Ayrıcalıksız PVA uygulamaları için [SDK](sdk/) ve [örnekler](user/). Bazı yerleşik uygulamalar ve sürücüler çekirdek yetkisiyle çalışır.

## Durum ve güvenlik

Geliştirme sürümüdür. Sınamalar QEMU sanal makinelerinde yapılıyor. Fiziksel PC uyumluluğu, güvenlik denetimi ve günlük kullanım güvenilirliği doğrulanmadı. Medya imzasızdır. Denemeler için yalnızca geçici sanal disk kullan. Kurulum onaydan sonra seçilen boş diske bölüm tablosu ve sistem yazar.

`main` derlenebilir kaynakları ve testleri içerir. UEFI ile 4096 baytlık mantıksal sektör kullanan NVMe ve VirtIO diskler de sınandı. Güncel durumu [DEVAM.md](DEVAM.md) belirtir. Git geçmişini çevrimdışı taşımak için temiz bir ana dalda `tools/devir` çalıştırılabilir.

## Hızlı başlangıç

Docker ve Bash varsa `tools/dev` komutu araçları hazırlayıp sistemi derler. `tools/dev python3 tests/machine.py` ile açılış sınanır. Yerel araçlar kuruluysa proje kökünden doğrudan çalıştır.

~~~sh
make -j4
make check check-hid
python3 tests/machine.py
~~~

Derleme çıktıları `out/Pruva.iso` ve `out/Pruva.img` dosyalarıdır. Depo tüm derleme girdilerini taşır. Derleme sırasında internetten ek kaynak indirilmez. Testler `.work/` altında geçici dosyalar oluşturur.

## Lisanslar

Dahil edilen bileşenlerin lisansları [third_party](third_party/) ve [media/fonts](media/fonts/) dizinlerindedir. [Bildirim betiği](scripts/notices.py) bunları medyadaki LISANS.TXT dosyasında toplar. Projeye özgü kod ve görseller için ayrıca bir açık kaynak lisansı seçilmedi.
