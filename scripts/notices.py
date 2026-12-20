"""Bundle third-party notices for delivery on FAT and ISO media."""
from pathlib import Path
import sys
root=Path(__file__).resolve().parents[1]
docs=[
    ("minimp3  •  CC0 1.0","third_party/minimp3/LICENSE"),
    ("dr_flac v0.12.42  •  David Reid  •  MIT-0","third_party/dr_flac/LICENSE"),
    ("lwIP 2.2.1  •  BSD","third_party/lwip/COPYING"),
    ("BearSSL 0.6  •  MIT","third_party/bearssl/LICENSE.txt"),
    ("Mozilla NSS  •  MPL 2.0","third_party/mozilla/LICENSE.txt"),
    ("Inter  •  SIL Open Font License 1.1","media/fonts/LICENSE.txt"),
    ("DejaVu Sans ve Sans Mono  •  Bitstream Vera","media/fonts/LICENSE-DejaVu.txt"),
    ("Apache License 2.0","media/fonts/Apache-2.0.txt"),
    ("GPL 2.0  •  Debian paketleme notlarında anılan lisans","third_party/GPL-2.txt")
]
lines=["""Pruva 2026.12
Üçüncü taraf bileşenleri ve lisanslar

Bu bildirimler aşağıdaki bileşenlere aittir. Pruva'nın kendi çekirdeği,
önyükleyicileri, sürücüleri ve arayüzü için ayrıca bir lisans tanımlamaz.
Tam kaynak paketinde ilgili dosyalar, sürümler ve üretim betikleri yer alır.
Mozilla kök sertifikalarının kaynak verisi third_party/mozilla/certdata.txt
dosyasında ve ISO'nun KAYNAK dizinindedir. Genel sertifika listesi Debian
ca-certificates paketinin 20250419+deb13u1 sürümünden alınmıştır.

Third-party notices follow. Mozilla root data is distributed under MPL 2.0.
See KAYNAK/certdata.txt on the ISO and third_party/mozilla/ in the accompanying
source archive for the source form and scripts/anchors.py for conversion."""]

for name,file in docs:
    lines+=['\n'+'='*72,name,'='*72]
    if 'lwip/' in file or 'bearssl/' in file:
        copyrights=set()
        for p in sorted((root/file).parent.rglob('*')):
            if p.suffix not in ('.c','.h'):continue
            for line in p.read_text(errors='replace').splitlines():
                clean=line.strip(' \t*/')
                if clean.lower().startswith('copyright '):copyrights.add(clean)
        lines+=sorted(copyrights)
    lines.append((root/file).read_text().rstrip())
Path(sys.argv[1]).write_bytes(('\n'.join(lines)+'\n').replace('\n','\r\n').encode())
