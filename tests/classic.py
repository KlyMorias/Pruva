"""Exercise non-xHCI USB controllers with the PS/2 controller disabled."""
import subprocess,sys
from machine import WORK
from hubs import HubDesk
from exchange import digest

MODELS={'uhci':'piix3-usb-uhci','ohci':'pci-ohci','ehci':'usb-ehci'}
def test(model,efi):
    bus={'uhci':'UHCI','ohci':'OHCI','ehci':'EHCI'}[model]
    base=WORK/('usb-'+model+'-data');base.mkdir(exist_ok=True,parents=True)
    card=base/'ornek.fat'
    with card.open('wb') as f:f.truncate(24<<20)
    subprocess.run(['mkfs.fat','-F','16','-n','PRUVA',card],check=True)
    source=base/'Ornek.txt';source.write_text('Pruva\n'*2049)
    subprocess.run(['mcopy','-i',card,source,'::/'],check=True)
    checksum=digest(card)
    opts=['-device',MODELS[model]+',id=host',
          '-drive',f'file={card},format=raw,readonly=on,if=none,id=flash',
          '-device','usb-tablet,bus=host.0,port=2,id=pointer']
    if model=='ehci':
        location='1'
        opts+=['-device','usb-storage,bus=host.0,port=3,drive=flash,id=stick']
    else:
        location='1.2'
        opts+=['-device','usb-hub,port=1,bus=host.0,id=hub',
               '-device','usb-storage,bus=host.0,port=1.4,drive=flash,id=stick']
    opts+=['-device',f'usb-kbd,port={location},bus=host.0,id=keys']
    fw='efi' if efi else 'bios'
    with HubDesk('usb-'+model+'-'+fw,efi=efi,chipset='pc,i8042=off',extra=opts) as v:
        v.ready();print(v.read()[-980:],flush=True)
        for expected in [bus+' input address=','kind=3','kind=1',bus+' storage address=']:
            v.wait(expected,5)
        assert 'PS/2 keyboard=1' not in v.read()
        v.click(455,477);v.wait('DESKTOP live',7)
        v.launch('aktar');v.wait('Exchange: FAT16 source=0 entries=1',12)
        v.key('ret',.53);v.wait('Exchange: imported type=2 bytes=12294',18)
        v.clean_shot('copied')
        mark=len(v.read());v.call('device_del',id='stick');v.wait(bus+' released address=',7,mark)
        v.key('alt-f4',.5)
        for _ in range(3):
            mark=len(v.read());v.call('device_del',id='keys');v.wait(bus+' released address=',8,mark)
            mark=len(v.read())
            v.call('device_add',driver='usb-kbd',bus='host.0',port=location,id='keys')
            v.wait('kind=1',8,mark)
            v.key('meta_l-e',.55);v.wait('Window open: Dosyalar',5,mark)
            v.key('alt-f4',.53);v.wait('Window closed: Dosyalar',5,mark)
        mark=len(v.read());v.call('device_del',id='pointer');v.wait(bus+' released address=',8,mark)
        mark=len(v.read());v.call('device_add',driver='usb-tablet',bus='host.0',port='2',id='again')
        v.wait('kind=3',8,mark);v.click(972,845);v.wait('Window open: Ayarlar',6,mark)
        assert 'PANIC' not in v.read()
    assert digest(card)==checksum
    print('PASS',model,fw,'no PS/2, keyboard, absolute tablet, FAT16 read only, reconnect',flush=True)
if __name__=='__main__':
    for model in [x for x in sys.argv[1:] if x in MODELS] or MODELS.keys():
        for efi in ([False] if '--bios' in sys.argv else [False,True]):test(model,efi)
