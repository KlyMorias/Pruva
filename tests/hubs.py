"""Two USB hub tiers, boot-time and hot-plugged HID, read-only BOT media."""
from machine import VM
from interact import Desk
from exchange import digest
from PIL import Image
from machine import WORK
import subprocess
import time

class HubDesk(Desk):
    def __init__(self,name,**args):
        VM.__init__(self,name,**args)

def test(efi):
    base=WORK/'hubs'
    base.mkdir(exist_ok=True,parents=True)
    card=base/'usb.img'
    with card.open('wb') as f:f.truncate(24<<20)
    subprocess.run(['mkfs.fat','-F','16','-n','ACIK',card],check=True)
    f=base/'ornek.txt'
    f.write_text('Pruva\n',encoding='utf-8')
    subprocess.run(['mcopy','-i',card,f,'::/'],check=True)
    before=digest(card)
    opts=['-device','qemu-xhci,id=xhci','-device','usb-hub,port=1,bus=xhci.0,id=main,port-power=on',
          '-device','usb-hub,port=1.3,bus=xhci.0,id=child',
          '-device','usb-kbd,port=1.3.2,bus=xhci.0,id=keys',
          '-device','usb-tablet,port=1.4,bus=xhci.0,id=pointer',
          '-drive',f'file={card},format=raw,readonly=on,if=none,id=flash',
          '-device','usb-storage,port=1.3.4,bus=xhci.0,id=stick,drive=flash']
    with HubDesk('hub-'+('efi' if efi else 'bios'),efi=efi,chipset='q35',extra=opts) as v:
        v.ready()
        print(v.read()[-1050:],flush=True)
        for expected in ['depth=1 route=3','USB storage slot=','kind=3','kind=1']:
            v.wait(expected,6)
        v.click(455,477)
        v.wait('DESKTOP live',6)
        v.launch('aktar')
        v.wait('Exchange: FAT16 source=0 entries=1',6)
        v.key('ret',.5);v.wait('Exchange: imported type=2 bytes=6',8)
        v.clean_shot('transfer')
        mark=len(v.read());v.call('device_del',id='stick')
        v.wait('USB released',8,mark)
        v.key('alt-f4',.4)
        for j in range(4):
            mark=len(v.read())
            v.call('device_del',id='keys')
            v.wait('USB released',8,mark)
            mark=len(v.read())
            v.call('device_add',driver='usb-kbd',bus='xhci.0',port='1.3.2',id='keys')
            v.wait('kind=1',8,mark)
            v.key('meta_l-e',.45)
            v.wait('Window open: Dosyalar',5,mark)
            v.key('alt-f4',.5)
            v.wait('Window closed: Dosyalar',5,mark)
        for child in ['keys','pointer','child','main']:
            mark=len(v.read());v.call('device_del',id=child)
            v.wait('USB released',8,mark)
        mark=len(v.read())
        v.call('device_add',driver='usb-hub',bus='xhci.0',port='1',id='back',ports=4)
        v.wait('USB hub slot=',8,mark)
        v.call('device_add',driver='usb-tablet',bus='xhci.0',port='1.1',id='mouse2')
        v.wait('kind=3',8,mark)
        v.click(962,845)
        v.wait('Window open: Ayarlar',5,mark)
        assert all(bad not in v.read() for bad in ['PANIC','xHCI command','xHCI control','endpoint stopped'])
        print('PASS USB hub nested HID, read-only FAT16, detach, reconnect, new hub at runtime','UEFI' if efi else 'BIOS',flush=True)
    assert before==digest(card)

if __name__=='__main__':
    for firmware in [False,True]:test(firmware)
