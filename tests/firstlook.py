"""Welcome-sheet preview, cancellation, install, and cross-firmware cold boot."""
from interact import Desk
from machine import WORK
from PIL import Image,ImageChops
import sys

def test(full):
    target=WORK/'first-style.raw'
    with target.open('wb') as f:f.truncate(192<<20)
    with Desk('first-style',chipset='q35',disk=target) as v:
        v.ready()
        v.clean_shot('welcome')
        v.click(568,251)
        v.wait('Welcome selection 4')
        v.clean_shot('style')
        v.click(620,535)
        v.wait('wall=0 icons=3 glass=0')
        v.click(475,650)
        v.wait('wall=0 icons=3 glass=1')
        v.key('f4',.5)
        v.wait('Welcome: theme=1 wall=0 icons=3 glass=1')
        v.key('f5',.6)
        v.wait('Welcome: theme=1 wall=1 icons=3 glass=1')
        v.clean_shot('preview')
        v.key('esc',.65)
        v.clean_shot('canceled')
        a=Image.open(v.dir/'welcome.png').convert('RGB')
        b=Image.open(v.dir/'canceled.png').convert('RGB')
        assert not ImageChops.difference(a,b).getbbox(),'Cancel changed the interface'
        mark=len(v.read())
        v.key('f6',.3)
        v.key('left',.24)
        v.key('f4',.35)
        v.key('f5',.2)
        v.wait('Welcome: theme=1 wall=1 icons=3 glass=0',8,mark)
        v.clean_shot('selection')
        v.key('ret',.43)
        v.clean_shot('applied')
        v.key('f2',.5);v.wait('SETUP disk selection')
        v.key('down',.3);v.clean_shot('selection-disk')
        v.key('ret',.4);v.wait('SETUP step=1')
        v.clean_shot('person')
        if not full:return
        v.key('ret',.44);v.key('spc',.47);v.clean_shot('confirm');v.key('ret')
        v.wait('INSTALL complete',90)
        v.key('ret',.4);v.proc.wait(10)
    with Desk('first-style-boot',chipset='q35',source=None,efi=True,disk=target) as v:
        v.ready()
        assert 'Desktop style: dark=1 icons=3 glass=0' in v.read()
        v.key('meta_l-shift-i',.65);v.clean_shot('prefs')
    print('PASS welcome appearance by pointer and keyboard, cancel pixel identity, BIOS install and UEFI cold boot')
if __name__=='__main__':test('--preview' not in sys.argv)
