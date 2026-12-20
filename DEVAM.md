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
| `main` | Doğrulanmış başlangıç sürümü ve oturumlar arası aktarım bilgileri |
| `vm-2026.12-01` | İlk korunan sürüm. Kod `580ac6f`, kılavuzla birlikte `5460b86` |
| `work/4kn` | `c401c50` ile dahili 4Kn desteği çalışıyor. `9a563c7` önceki, eksik taslak. Doğrudan son commit'i kullan. |
| `work/dev-env` | `5e75ee1` ile Docker tabanlı derleme ve QEMU çalıştırıcısı. Başlangıçta `tools/dev --help` çalıştır. |

**Sıradaki iş** son iki dalın doğrulamalarını bitirip ana dala birlikte almak. Ana dalda yer alanları tekrar birleştirme. Değişiklik öncesi ve sonrası [derleme notlarına](docs/GELISTIRME.md) göre QEMU testleri yap. Ardından gerçek PC uyumluluğu, veri güvenliği, günlük işlevler ve masaüstü kalitesini geliştirmeye devam et. Oturumu kapatmadan önce bu dosyadaki durumu güncelle, çalışmayı Git’e işle ve yetkili özel depodaki dalı doğrula. Çalışmayan taslakları ayrı bir dalda tut.

## Ürün öncelikleri

- Türkçe iletişim kur. Pruva özgün, x86-64, kendi başına açılan bir işletim sistemi olacak. Linux tabanına geçme. Ana makine ve Docker, geliştirme araçlarını sağlar.
- İşlevselliğe öncelik ver. Kullanıcıdan test yapmasını bekleme. Kurulum, dosya güvenliği, soğuk açılış, kurtarma, sürücüler ve uygulamalar öncelikli.
- Profesyonel masaüstü, cam yüzeyler, koyu ve açık görünüm, siyah, beyaz, renkli ve şeffaf simge seçenekleri korunmalı. Küçük ekranda ve yüksek ölçekte de yerleşimi sınamayı unutma.
- Testler geçici sanal diskler üzerinde yapılır. Fiziksel diske yazma. Gerçek PC'lerde denenmiş veya üretim güvenliği onaylanmış gibi sunma.
- Genel dağıtımdan önce `docs/BASLA.TXT`, yerleşik kılavuz ve sürüm notlarını güncelle. ISO, USB görüntüsü, hazır VM, kaynaklar, test matrisi ve SHA-256 listesini hazırlayıp doğrula.

## Kanıtlanmış durum

İlk kaynak commit’i GitHub’dan ve taşınabilir yedekten ayrı ayrı açıldı. Aynı araçlarla oluşturulan ISO ve IMG dosyaları birebir eşleşti. `make check check-hid check-volume` ve `tests/media.py` geçti. `tests/machine.py` ISO ve IMG ile BIOS ve UEFI’yi açtı. `tests/install.py sata` ve `tests/install.py nvme` geçici diske kurulum ve kurulum medyası olmadan açılışı doğruladı. `tests/forms.py` Türkçe arama, onay ve iptali yerel HTTP servisine karşı sınadı.

`work/4kn` üzerinde `make check-volume check-blocks check-exfat layouts` ile `python3 tests/native_disk.py` geçti. NVMe ve VirtIO diskler gerçek 4096 baytlık mantıksal sektör bildirdi. 384 MiB sanal hedefte FAT32 EFI bölümü 272 MiB. İki GPT, FAT16 paylaşımı, Türkçe adlarla üç dışa aktarma, yedek sistemden açılış, açık onaylı onarım ve onarım sonrasında tüm diskin birebir SHA-256 eşleşmesi doğrulandı. Dört profil ve hata enjeksiyonu RAM diskte sınandı. `tests/blocks.py --vm` ile `tests/exfat.py --native4k` harici salt okunur aygıtlara yöneliktir.

## Sınırlar

UEFI uygulaması imzasızdır. Harici USB dosya sistemi desteği salt okunur. PRUVAPAY alanı şifresizdir. Bazı yerleşik uygulamalar ve sürücüler çekirdek yetkisiyle çalışır. Pusula JavaScript çalıştırmaz. Donanım ve dosya biçimi desteğini doğrulanan senaryolarla sınırla. Farklı hesaplar arasında çalışma dizini, sohbet ve çalışan süreçler otomatik taşınmaz.
