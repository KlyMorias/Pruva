"""ICH9 EHCI routes a USB 1.1 root device to one of three UHCIs."""
from hubs import HubDesk
import sys
def boot(efi):
    args=['-device','ich9-usb-ehci1,id=ehci,bus=pcie.0,addr=1d.7']
    for i in range(3):
        args+=['-device',f'ich9-usb-uhci{i+1},masterbus=ehci.0,firstport={i*2},bus=pcie.0,addr=1d.{i},multifunction=on']
    args+=['-device','usb-kbd,bus=ehci.0,usb_version=1,port=3,id=first',
           '-device','usb-tablet,bus=ehci.0,usb_version=2,port=2,id=point']
    with HubDesk('companion-'+('efi' if efi else 'bios'),chipset='q35,i8042=off',efi=efi,extra=args) as v:
        v.ready();print(v.read()[-920:],flush=True)
        v.wait('EHCI input address=',3);v.wait('UHCI input address=',4)
        v.click(455,477);v.wait('DESKTOP live',6)
        v.key('meta_l-i',.5);v.wait('Window open: Ayarlar',5)
        v.key('alt-f4',.6)
        mark=len(v.read())
        v.call('device_del',id='first')
        v.wait('UHCI released',7,mark)
        v.call('device_add',driver='usb-kbd',bus='ehci.0',usb_version=2,port='3',id='second')
        v.wait('EHCI input address=',7,mark)
        v.key('meta_l-e',.55);v.wait('Window open: Dosyalar',6,mark)
        mark=len(v.read())
        v.call('device_del',id='second');v.wait('EHCI released',7,mark)
        v.call('device_add',driver='usb-kbd',bus='ehci.0',usb_version=1,port='3',id='third')
        v.wait('UHCI input address=',8,mark)
        v.key('alt-f4',.5);v.wait('Window closed: Dosyalar',6,mark)
        v.clean_shot('done')
        assert 'PANIC' not in v.read()
        print('PASS USB2, USB1 companion attach, changed speed, reattach without PS/2','UEFI' if efi else 'BIOS',flush=True)
if __name__=='__main__':
    boot(False)
    if '--bios' not in sys.argv:boot(True)
