# Pruva'yı başka bir hesapta sürdürme

**20 Aralık 2026 · İlk devir noktası**
Bu dosya, projeyi eski sohbet geçmişi olmadan devralabilmen için hazırlanmıştır. Kodu değiştirmeden önce `git status --short --branch`, `git branch -a` ve `git log -5 --oneline --decorate` ile bulunduğun sürümü kontrol et. Daha yeni bir devir notu varsa onu esas al.

## Yeni sohbet için hazır mesaj

> Bu depodaki Pruva projesini devral. Önce DEVAM.md, README.md ve docs/GELISTIRME.md dosyalarını ve son commit’leri oku. Mevcut çalışmayı kaybetmeden kaldığı yerden devam et. Linux tabanlı olmayacak. İşlevselliğe öncelik ver. Türkçe masaüstünü profesyonel tut, cam efektlerini ve dört simge görünümünü koru. Testleri kendin QEMU’da yap. Fiziksel diske yazma. Çalışan ana dalı koru. Başarılı değişiklikleri ve VM sonuçlarını DEVAM.md ile birlikte Git’e kaydet.

## Hangi sürüm?

- `main`, son doğrulanan 512 baytlık dahili disk düzenine ait kaynakları içerir. İlk kaynak commit’i `580ac6f`. Aynı kaynaklar ve devir belgesi `vm-2026.12-01` etiketiyle saklanır.
- `work/4kn`, başlanmış fakat henüz bütünleştirilmemiş dahili 4Kn çalışmasıdır. **İlk devir noktasında bu dalın derlenmesi beklenmiyor.** Ana dalın veya sonradan eklenmiş değişikliklerin üzerine yazma.
- Tam Git aktarımında `git branch -a` ile uzak dalı gör. Gerekiyorsa `git switch --track origin/work/4kn` ile yerel dal oluştur. Dal zaten yerelse `git switch work/4kn` yeterlidir.
- Ham ZIP kullanılıyorsa `Pruva/` dizini ana kaynakları, `4kn.patch` dosyası ayrı dal farkını içerir. Git geçmişi için paketteki `Pruva.bundle` tercih edilir. Yama ve dal aynı değişikliği taşır. İkisini art arda uygulama.

## Amaç ve öncelikler

Kendi çekirdeği üzerinde açılan, son kullanıcıya dönük bir x86-64 işletim sistemi. Türkçe iletişim kur. Hedef gerçek PC desteği, doğrulama ortamı ise sanal makine. Kullanıcının deneme yapması gerekmiyor. Kurulum, dosya güvenliği, sürücüler, uygulama işlevleri ve soğuk açılış öncelikli. Cam efektleri, okunaklı pencere düzeni ve siyah, beyaz, renkli, şeffaf simge seçenekleri korunmalı. Yeni masaüstü geliştirmelerinde küçük ekran ve yüksek ölçek testlerini tekrar et.

## İlk devam işi

1. `main` üzerinde temiz bir derleme al. [Komutlar ve bağımlılıklar](docs/GELISTIRME.md) ile sanal SATA kurulumunu ve yeniden açılışı doğrula. Üretilen dosyaları veya oturuma özel yolları depoya ekleme.
2. `work/4kn` ile ana dalın farkını incele. `include/format.h` içinde DiskPlan ve `disk/format.c` içinde GPT, FAT32 ve FAT16 geometrisi başlatıldı. `include/storage.h` ile `scripts/image.c` da değişti. Diğer çağrılar ve sürücüler henüz taşınmadı.
3. Ortak adres birimini 512 bayt tut. Dahili 4096 baytlık aygıtta her fiziksel istek sekiz birime hizalanmalı. Kısmi yazma komşu verileri korumalı. Önce RAM hedefi ve hata enjeksiyonuyla sınayıp sonra NVMe ve VirtIO ile QEMU’da doğrula. 4Kn için UEFI, en az 384 MiB disk ve 272 MiB FAT32 ESP planlandı. BIOS ve 512n/512e disk düzenini değiştirme.
4. `disk/storage.c`, `disk/install.c`, `disk/service.c`, `disk/fs.c`, `disk/store.c`, `disk/exchange.c`, kurulum ve aktarım arayüzlerindeki sabit sektör sayılarını denetle. Özellikle EFI yükleyicisi ile lisans dosyasını ayrı kümelere hizala. İki sistem kopyasını, profil sınırlarını, yedek GPT’yi, FAT kopyalarını ve kısmi yazma sonrası verileri doğrula.
5. En son `tests/volume.c` ve yeni 4Kn VM senaryolarıyla kesinti, dolu disk reddi, onarım, profil ve dışa aktarma denetimleri ekle. `tests/blocks.py --vm` ve `tests/exfat.py --native4k` harici, salt okunur aygıtlar içindir. Dahili disk kurulumunun kanıtı sayılmaz.
6. Dağıtım öncesinde `docs/BASLA.TXT` içindeki eski önizleme başlığını ve kullanım kılavuzunu güncelle. Geniş test kümesini çalıştır, ISO, USB görüntüsü, VM paketi, SHA-256 listesi ve bilinen sınırlamaları hazırla.

## Son doğrulama

Kaynaklar ayrı dizinde sıfırdan derlendi. İki derlemenin ISO ve IMG dosyaları eşleşti. Bu özet bu kaynak commit’ine aittir. Farklı araç sürümleri farklı ikili çıktı üretebilir.

| Denetim | Sonuç |
| --- | --- |
| `make check check-hid` | Web yanıtı, formlar, USB raporları ve 24.000 değiştirilmiş HID girdisi geçti |
| `python3 tests/media.py` | İki GPT, FAT16, FAT32, El Torito ve bozuk çekirdeğin BIOS ve UEFI’de reddi geçti |
| `python3 tests/machine.py` | ISO ve IMG ile BIOS ve UEFI açılışları geçti |
| `python3 tests/install.py sata` | Boş 128 MiB sanal SATA diske kurulum, ISO olmadan açılış ve PruvaFS bağlama geçti |
| `python3 tests/forms.py` | Yerel HTTP üzerinden Türkçe arama, onay, iptal ve geri dönüş geçti |

~~~text
f6a9039994de191e6a5d2f4308f579c14d3e021947773167b52d707e25ff29e4  out/Pruva.iso
dc44f8f437869a61b598a7f257c35b3eceaa39b1a719a647e5f8c6d530d8dce7  out/Pruva.img
~~~

## Çalışma sınırları

Gerçek donanım denenmedi. Sistem üretim güvenliği için denetlenmedi. UEFI uygulaması imzasız. Harici USB dosya aktarımı salt okunur, PRUVAPAY alanı şifresizdir. Ağ ve multimedya desteği biçim ve sürücüyle sınırlıdır. Ana dalı güncellemeden önce test sonuçlarını, değişen dosya biçimlerini ve yarım kalan işleri bu dosyada güncelle. Yeni hesap eski sohbetin mesajlarına, bulut bilgisayarına veya özel yetkilerine otomatik erişmez.
