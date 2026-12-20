"""Pins are independent from windows; test reorder, cancel, reboot and reset."""
from machine import WORK
from interact import Desk
from install import run
import shutil,sys,time

def test(reuse=False):
    if not reuse:run('sata',192,'dock',['shift-p','r','u','v','a'])
    disk=WORK/'dock-ordered.raw'
    shutil.copyfile(WORK/'dock-install.raw',disk)
    with Desk('dock-pins',disk=disk,source=None,chipset='q35') as v:
        v.ready()
        v.drag(541,844,481,844)
        v.wait('Dock: app=1 index=0',5)
        mark=len(v.read())
        v.drag(481,844,731,565)
        assert 'Dock: app=' not in v.read()[mark:]
        v.key('meta_l-1',.57)
        v.wait('Window open: Pusula',5)
        v.key('alt-f4',.38)
        v.key('ctrl-spc',.48);v.text('dalga');v.key('shift-f10',.42)
        v.wait('Dock menu: app=16 pinned=-1',6)
        v.key('down',.26);v.key('ret',.48)
        v.wait('Dock: app=16 index=9',6)
        v.move(991,847);v.button(True);v.move(610,810,.37)
        v.shot('drag');v.move(451,844,.27);v.button(False,delay=.5)
        v.wait('Dock: app=16 index=0',6)
        v.key('meta_l-1',.52)
        v.wait('Window open: Dalga',5)
        v.click(451,844,'right')
        v.wait('Dock menu: app=16 pinned=0',6)
        v.clean_shot('menu')
        v.key('down',.28);v.key('ret',.32)
        v.wait('Dock: app=16 index=-1',6)
        assert 'Window closed: Dalga' not in v.read()
        v.key('alt-f4',.52)
        v.wait('Window closed: Dalga',5)
        v.clean_shot('after')
        v.key('alt-f4',.5);v.key('ret',.5)
        v.proc.wait(12)
    with Desk('dock-reboot',disk=disk,source=None,chipset='q35') as v:
        v.ready();v.key('meta_l-1',.54)
        v.wait('Window open: Pusula',5)
        v.key('alt-f4',.42)
        v.click(414,846,'right')
        v.wait('Dock menu: app=-1',6)
        v.key('down',.29);v.key('ret',.44)
        v.wait('Dock: restored defaults',6)
        v.key('meta_l-1',.48)
        v.wait('Window open: Dosyalar',6)
        assert 'PANIC' not in v.read()
    print('PASS drag, cancel, launcher pin, unpin running app, key shortcuts, cold boot and reset')
if __name__=='__main__':test('--reuse' in sys.argv)
