# Pruva'yı yeni bir sohbetten devral

**20 Aralık 2026 · Son kayıt noktaları GitHub'dadır.** Bu dosya önceki sohbet geçmişine ihtiyaç duymadan çalışmaya devam edebilmek içindir.

## Yeni sohbete yazılacak mesaj

> Pruva’yı devral. Önce DEVAM.md dosyasını ve son commit’leri oku. Çalışan ana dalı koruyarak kaldığın yerden devam et. Testleri kendin QEMU’da yap.

## Nereden başlamalı?

1. GitHub hesabının `KlyMorias/Pruva` özel deposuna eriştiğini doğrula. Yeni Codex çalışma alanında bu depoyu seç. Sadece bir bağlantıyı yapıştırmak özel depoya erişim vermez.
2. Durumu denetle. Yerel değişiklikleri silme veya başka bir hesabın yeni çalışmasının üzerine yazma.

~~~sh
git status --short --branch
git remote -v
git fetch origin --tags
git branch -avv
git log --all --oneline --decorate --graph -12
~~~

3. Çevrimdışı Git paketi kullanılıyorsa `git clone --branch main Pruva.bundle Pruva-Git` ile aç. Paketin `origin` kaynağı yerel dosyadır. Güncel GitHub dallarına erişebiliyorsan onları ayrıca kontrol et. Özel anahtar, parola veya erişim belirtecini kullanıcıdan isteme.
4. Depoda bekleyen dallar varsa her birinin son commit'inin ana dalda bulunup bulunmadığını `git branch -r --merged origin/main` ile kontrol et. Eski bir yama veya aynı değişiklikleri tekrar uygulama.

## Aktarım durumu

| Konum | Durum |
| --- | --- |
| `main` | Çalışan kaynaklar, testler, geliştirme araçları ve devir rehberi |
| `vm-2026.12-01` | İlk korunan sürüm. Kod `580ac6f`, kılavuzla birlikte `5460b86` |
| `vm-2026.12-02` | Dahili 4Kn, 512e sınamaları, Docker araçları ve `tools/devir` |
| `vm-2026.12-03` | Profil doğrulaması, kullanılabilir alan ve onaylı düzenleme |
| `vm-2026.12-04` | Pusula’da onaylı, doğrudan diske büyük dosya indirme |
| `vm-2026.12-05` | USB giriş kuyrukları, zamanlama ve klavye yük sınaması |
| `vm-2026.12-06` | Altı bağımsız web bağlantısı ve duraklatılabilen indirmeler |

`work/4kn`, `work/dev-env`, `work/storage-care`, `work/downloads`, `work/input-queue` ve `work/web-tabs` dalları ana dala alındı. Eski `9a563c7` taslağını ve önceki devir paketindeki 4Kn yamasını tekrar uygulama. Sonraki çalışmalara güncel `origin/main` üzerinden başla. Varsa henüz birleşmemiş dalları kontrol et.

**Sıradaki iş** gerçek PC uyumluluğunu, veri güvenliğini ve günlük kullanımı geliştir. Yeni bir hesapta derleme ve testleri tek komutla tekrarlamak için denetim aracını tamamla. Her deneme için ayrı bir sanal disk alanı oluştur ve geçen, kalan ve yarım kalan işlemleri ayır. Ardından donanım uyumluluğu ile arayüzün akıcılığına odaklan. [Derleme notlarına](docs/GELISTIRME.md) göre QEMU testleri yap. Çalışırken düzenli kayıt noktaları oluştur, çalışmayan taslakları ayrı bir dalda tut ve bu dosyayı güncel bırak. Yeni kayıtları yetkili özel depoya gönderip uzak dalın aynı commit’te olduğunu doğrula. Çevrimdışı kopya için temiz ana dalda `tools/devir` çalıştır.

## Ürün öncelikleri

- Türkçe iletişim kur. Pruva özgün, x86-64, kendi başına açılan bir işletim sistemi olacak. Linux tabanına geçme. Ana makine ve Docker, geliştirme araçlarını sağlar.
- İşlevselliğe öncelik ver. Kullanıcıdan test yapmasını bekleme. Kurulum, dosya güvenliği, soğuk açılış, kurtarma, sürücüler ve uygulamalar öncelikli.
- Profesyonel masaüstü, cam yüzeyler, koyu ve açık görünüm, siyah, beyaz, renkli ve şeffaf simge seçenekleri korunmalı. Küçük ekranda ve yüksek ölçekte de yerleşimi sınamayı unutma.
- Testler geçici sanal diskler üzerinde yapılır. Fiziksel diske yazma. Gerçek PC'lerde denenmiş veya üretim güvenliği onaylanmış gibi sunma.
- Genel dağıtımdan önce `docs/BASLA.TXT`, yerleşik kılavuz ve sürüm notlarını güncelle. ISO, USB görüntüsü, hazır VM, kaynaklar, test matrisi ve SHA-256 listesini hazırlayıp doğrula.

## Kanıtlanmış durum

İlk kaynak commit’i GitHub’dan ve taşınabilir yedekten ayrı ayrı açıldı. Aynı araçlarla oluşturulan ISO ve IMG dosyaları birebir eşleşti. `make check check-hid check-volume` ve `tests/media.py` geçti. `tests/machine.py` ISO ve IMG ile BIOS ve UEFI’yi açtı. `tests/install.py sata` ve `tests/install.py nvme` geçici diske kurulum ve kurulum medyası olmadan açılışı doğruladı. `tests/forms.py` Türkçe arama, onay ve iptali yerel HTTP servisine karşı sınadı.

`work/4kn` üzerinde `make check-volume check-blocks check-exfat layouts` ile `python3 tests/native_disk.py` geçti. NVMe ve VirtIO diskler gerçek 4096 baytlık mantıksal sektör bildirdi. 384 MiB sanal hedefte FAT32 EFI bölümü 272 MiB. İki GPT, FAT16 paylaşımı, Türkçe adlarla üç dışa aktarma, yedek sistemden açılış, açık onaylı onarım ve onarım sonrasında tüm diskin birebir SHA-256 eşleşmesi doğrulandı. Dört profil ve hata enjeksiyonu RAM diskte sınandı. `tests/blocks.py --vm` ile `tests/exfat.py --native4k` harici salt okunur aygıtlara yöneliktir.

Ayrı Docker ortamında temiz derleme ile üretilen ilk ISO ana makinedeki ISO ile eşleşti. BIOS, UEFI, SATA ve GET form sınamaları konteynerde de geçti. `make check-blocks` ATA IDENTIFY için 512n, 512e, 4Kn ve geçersiz değerleri sınar. QEMU ile 512e SATA ve IDE kurulumu, 512 baytlık SATA ve IDE kurulumu ve medyasız soğuk açılışlar sınandı.

Depolama yöneticisi için `make check-packing` 7.000 yerleşimi ve 148.081 kopyalama hedefini sınadı. SATA ve yerel 4Kn NVMe sanal disklerinde kaydedilmiş iki büyük dosya, düzenleme sonrası soğuk açılışta kaynaklarıyla eşleşti. F5 ve ilk denetim aşamasında iptal, diskin tamamını birebir aynı bıraktı. `make check-volume` ilk ve ikinci PruvaFS kayıtlarında hata enjeksiyonu ile şifreli ve düz profil testlerini içerir.

Pusula büyük indirme denemeleri HTTP ile ve ayrı test sertifikası kullanan HTTPS ile geçti. 9 MiB + 317 baytlık örnek dosya kalıcı diskte soğuk UEFI açılışından sonra birebir eşleşti. Kaydetmeden vazgeçmek diskin hiçbir baytını değiştirmedi. Onay sonrası durdurulan veya yarım kalan indirmeler klasöre eklenmedi. Yeni dağıtım için yerel test kökü barındıran `.work/local-ca` altındakileri kullanma.

`make check-hid` 5.000 USB zamanlamasını ve 24.000 hatalı veya değiştirilmiş HID girdisini denetledi. `tests/keyburst.py --all` ile xHCI, EHCI, OHCI ve UHCI için PS/2 kapalı BIOS ve UEFI kurulumlarında 267 karakter, dışa aktarılan dosyalarda 309 baytla tam olarak eşleşti. `tests/classic.py` ve `tests/companion.py` klavye ve işaretçi değişimlerini, USB hız geçişlerini ve salt okunur dosya erişimini denetledi. `tests/hotplug.py` 21 sökme işlemini tamamladı. Sınanan değerler sanal makinelere aittir.

Pusula sekmeleri için `tests/channels.py` ve `tests/channels.py --trusted` altı bağlantı, sekme kapatma ve yeniden kullanma, sırasız yanıt, iki açık bağlantıda ağ kesilmesiyle geçti. `tests/downloads.py` ile HTTP ve ayrı test kökünde HTTPS indirmeleri duraklatıldı. Beklerken diğer sekme açıldı, diskin SHA-256 değeri sabit kaldı. Sürdürme ikinci istek üretmedi. İndirme sonrasında soğuk UEFI açılışında 9.437.501 baytın özeti doğrulandı. `tests/tabs.py`, `tests/forms.py`, `tests/webimages.py`, `make check layouts check-volume` geçti.

## Sınırlar

UEFI uygulaması imzasızdır. Harici USB dosya sistemi desteği salt okunur. PRUVAPAY alanı şifresizdir. Bazı yerleşik uygulamalar ve sürücüler çekirdek yetkisiyle çalışır. Pusula JavaScript çalıştırmaz. Donanım ve dosya biçimi desteğini doğrulanan senaryolarla sınırla. Farklı hesaplar arasında çalışma dizini, sohbet ve çalışan süreçler otomatik taşınmaz.
