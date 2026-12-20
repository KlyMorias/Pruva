"""QEMU, no i8042. Boot with a relative USB mouse or a PenPartner,
then reconnect an unrelated absolute HID without restarting the guest."""
from machine import VM
from interact import Desk
from PIL import Image
import time,sys

class InputMachine(VM):
    button=Desk.button
    click=Desk.click
    move=Desk.move
    def rel(self,x,y):
        while x or y:
            dx=max(-68,min(68,x));dy=max(-68,min(68,y))
            self.call('input-send-event',events=[
                {'type':'rel','data':{'axis':axis,'value':v}}
                for axis,v in [('x',dx),('y',dy)] if v])
            x-=dx;y-=dy
            time.sleep(.09)

def trial(bus,device,efi):
    controller={'xhci':'qemu-xhci','uhci':'piix3-usb-uhci','ohci':'pci-ohci'}[bus]
    opts=['-device',controller+',id=host','-device','usb-kbd,bus=host.0,port=1,id=keys',
          '-device',device+',bus=host.0,port=2,id=pointer']
    name=f'hid-{bus}-{device}-'+('efi' if efi else 'bios')
    with InputMachine(name,extra=opts,chipset='pc,i8042=off',efi=efi) as v:
        v.wait('graphics ready',40)
        with Image.open(v.shot('boot')) as im:
            v.w,v.h=im.size
        assert 'map=1 flags=1' in v.read(),v.read()[-600:]
        if device=='usb-wacom-tablet':
            assert 'kind=6' in v.read(),v.read()[-600:]
            v.click(461,484)
        else:
            assert 'map=1 flags=2' in v.read(),v.read()[-600:]
            v.rel(461-v.w//2,484-v.h//2)
            v.button(True);v.button(False)
        v.shot('click')
        v.wait('DESKTOP live',5)
        v.key('meta_l-n',.5);v.wait('Window open: Notlar',5)
        v.key('alt-f4',.4)
        mark=len(v.read())
        v.call('device_del',id='pointer')
        v.wait('released',6,mark)
        v.call('device_add',driver='usb-tablet',bus='host.0',port='2',id='again')
        v.wait('map=1 flags=2',8,mark);v.click(985,846)
        v.wait('Window open: Ayarlar',5,mark)
        assert all(s not in v.read() for s in ('PANIC','transfer failed','endpoint stopped','xHCI control'))
        print('PASS',name,'click, keyboard, remove, absolute tablet, settings',flush=True)

if __name__=='__main__':
    for device in ['usb-wacom-tablet','usb-mouse']:
        for bus in ['xhci','ohci','uhci']:
            for efi in [False,True] if '--all' in sys.argv else [bus=='ohci']:
                trial(bus,device,efi)
