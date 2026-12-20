"""Connect and disconnect real QEMU USB HID endpoints after boot."""
from machine import VM
from interact import Desk
from PIL import Image
import time

def exercise():
    with VM('hotplug',extra=['-device','qemu-xhci,id=ctl']) as v:
        v.wait('graphics ready',30)
        im=Image.open(v.shot('boot'))
        v.w,v.h=im.size
        assert 'USB HID' not in v.read()
        v.call('device_add',driver='usb-tablet',id='tablet',bus='ctl.0',port='1')
        v.wait('kind=3',5)
        Desk.move(v,461,484)
        Desk.button(v,True);Desk.button(v,False)
        v.wait('DESKTOP live',5)
        for i in range(20):
            id='kbd'+str(i)
            mark=len(v.read())
            v.call('device_add',driver='usb-kbd',id=id,bus='ctl.0',port='2')
            v.wait('kind=1',6,mark)
            if i==0:
                v.key('meta_l-n',.45)
                v.wait('Window open: Notlar',5)
            if i==18:
                v.call('input-send-event',events=[{'type':'key','data':{'down':True,'key':{'type':'qcode','data':'shift'}}}])
                time.sleep(.12)
            if i==19:
                v.key('ctrl-n',.45);v.key('x',.5);v.shot('reattached')
            mark=len(v.read())
            v.call('device_del',id=id)
            v.wait('USB released',6,mark)
        assert 'xHCI command' not in v.read()
        mark=len(v.read())
        v.call('device_del',id='tablet')
        v.wait('USB released',6,mark)
        v.call('device_add',driver='usb-tablet',id='fresh',bus='ctl.0',port='1')
        v.wait('kind=3',6,mark)
        Desk.move(v,986,846);Desk.button(v,True);Desk.button(v,False)
        v.wait('Window open: Ayarlar',5)
        print('USB hotplug: PASS',v.read().count('USB released'),'disconnects')
if __name__=='__main__':exercise()
