"""Import a standalone binary, cancel its launch, then approve explicitly."""
from interact import Desk
from machine import WORK,OUT
from exchange import digest
from PIL import Image,ImageChops
import subprocess,hashlib

def test():
    d=WORK/'studio'
    d.mkdir(parents=True,exist_ok=True)
    bad=d/'Invalid.pva'
    bad.write_bytes(b'PVA1'+b'\xff'*200)
    src=OUT/'programs'/'form.pva'
    card=d/'apps.img'
    with card.open('wb') as f:f.truncate(32<<20)
    subprocess.run(['mkfs.fat','-F','16','-n','PRUVASDK',card],check=True)
    for a,b in ((bad,'Bad.pva'),(src,'Form.pva')):
        subprocess.run(['mcopy','-i',card,a,'::/'+b],check=True)
    before=digest(card)
    with Desk('studio',extra=['-drive',f'file={card},format=raw,if=none,readonly=on,id=card','-device','usb-storage,drive=card,bus=xhci.0']) as v:
        v.ready();v.key('ret',.6);v.launch('aktar')
        v.wait('Exchange: FAT16 source=0 entries=2',6)
        v.key('ret',.7)
        assert 'Exchange: imported' not in v.read()
        v.shot('invalid')
        v.key('down',.3);v.key('ret',.4)
        v.wait('Exchange: imported type=7',10)
        v.click(901,661)
        v.wait('Window open: Atölye arg=9',6)
        v.clean_shot('details')
        v.key('ret',.52);v.shot('confirm')
        v.key('esc',.45)
        assert 'Task ready:' not in v.read()
        v.key('ret',.44);v.key('ret',.55)
        v.wait('Studio: approved file=9',6);v.wait('Task first frame: CPL=3',8)
        v.key('spc',.45)
        a=Image.open(v.shot('form',.7))
        v.key('3',.5);v.key('c',.4)
        b=Image.open(v.shot('helix',.6))
        roi=(360,305,780,615)
        diff=ImageChops.difference(a.crop(roi).convert('RGB'),b.crop(roi).convert('RGB'))
        assert diff.getbbox() and sum(diff.convert('L').tobytes())>200000
        v.key('t',.35);wire=Image.open(v.shot('wire',.33))
        v.key('ctrl-s',.34);v.wait('PVA: saved record bytes=16 persistent=0',5)
        v.key('esc',.35);v.wait('Task released: frames=',4)
        mark=len(v.read());v.key('ret',.43);v.key('ret',.55)
        v.wait('PVA: loaded record bytes=16',6,mark)
        v.wait('Task first frame:',8,mark)
        restored=Image.open(v.shot('restored',.7))
        assert not ImageChops.difference(wire.crop(roi).convert('RGB'),restored.crop(roi).convert('RGB')).getbbox()
        v.key('esc',.38)
        v.key('alt-f4',.4);v.wait('Window closed: Atölye',4)
        assert 'Task stopped:' not in v.read()
        print(v.read()[-560:])
    assert digest(card)==before
    print('SHA256',hashlib.sha256(src.read_bytes()).hexdigest())
    print('PVA1 invalid rejection, user consent, CPL3, 3D models, stop: PASS')

if __name__=='__main__':test()
