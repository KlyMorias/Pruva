"""A real PNG round trip via xHCI, PruvaFS, gallery and FAT16."""
from interact import Desk
from install import run
from machine import WORK,ROOT
from exchange import digest,SHARE
import subprocess,shutil,sys

def test():
    source=ROOT/'media'/'Gece.png'
    raw=WORK/'gallery-disk.raw'
    shutil.copyfile(WORK/'sata-install.raw',raw)
    card=WORK/'gallery-card.img'
    with card.open('wb') as f:f.truncate(32<<20)
    subprocess.run(['mkfs.fat','-F','16','-n','KIYI',card],check=True)
    subprocess.run(['mcopy','-i',card,source,'::/Koy.png'],check=True)
    before=digest(card)
    with Desk('gallery',source=None,disk=raw,chipset='q35',extra=['-drive',f'file={card},format=raw,if=none,readonly=on,id=card','-device','usb-storage,drive=card,bus=xhci.0']) as v:
        v.ready()
        v.launch('aktar')
        v.wait('Exchange: FAT16 source=0 entries=1 depth=0',4)
        v.key('ret',.4)
        v.wait('Exchange: imported type=3 bytes='+str(source.stat().st_size),25)
        v.wait('PruvaFS: saved',12)
        v.shot('import',.4)
        v.click(901,661)
        v.wait('Window open: Galeri arg=9',10)
        v.shot('image',2.5)
        v.key('esc',.8);v.shot('thumbnails',1.7)
        v.key('alt-f4',.5)
        v.key('2',.5);v.key('end',.4);v.key('ret',.35);v.key('ret',.45)
        v.wait('Exchange: exported PRV00001.PNG',12)
        print(v.read()[-395:])
    assert digest(card)==before
    result=subprocess.check_output(['mtype','-i',f'{raw}@@{SHARE}','::/PRV00001.PNG'])
    assert result==source.read_bytes()
    print('USB FAT16 PNG import, gallery, byte-identical verified export: PASS')
if __name__=='__main__':
    if '--reuse' not in sys.argv:run('sata')
    test()
