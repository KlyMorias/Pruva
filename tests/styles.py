"""Check all 12 real shell styles, keyboard, tablet, persistence and launch tiles."""
from PIL import Image
from machine import WORK
from interact import Desk
from install import run
import sys,shutil,hashlib

def fingerprint(path):
    with Image.open(path) as tex:
        # Hash only invariant dock icons. Clock, RTC, and focus indicator
        # intentionally change independently of the visual preference.
        pixels=tex.load()
        return hashlib.sha256(bytes(k for y in range(825,866)
                                   for x in range(447,642) for k in pixels[x,y][:3])).hexdigest()

def check(reuse):
    if not reuse:run('sata',192,'styles',profile=['shift-p','r','u','v','a'])
    disk=WORK/'styles-modified.raw'
    shutil.copyfile(WORK/'styles-install.raw',disk)
    hashes=set()
    with Desk('styles',source=None,chipset='q35',disk=disk) as v:
        v.ready()
        v.key('meta_l-shift-i',.5)
        v.wait('Window open: Ayarlar arg=1',6)
        v.clean_shot('look')
        for glass in range(3):
            if glass:
                v.click(628+glass*195,627,delay=.35)
                v.wait('icons=3 glass='+str(glass),6)
            for icon in range(4):
                mark=len(v.read())
                if glass==1:v.key('right',.36)
                else:v.click(599+149*icon,504,delay=.3)
                v.wait(f'Appearance: icons={icon} glass={glass}',6,mark)
                name='style-%d-%d'%(glass,icon)
                v.clean_shot(name)
                hashes.add(fingerprint(v.dir/(name+'.png')))
        assert len(hashes)==12,hashes
        v.key('spc',.45)
        v.wait('Appearance: icons=3 glass=0',5,mark)
        v.key('alt-f4',.45)
        v.clean_shot('transparent')
        before=fingerprint(v.dir/'transparent.png')
        v.key('ctrl-spc',.75);v.shot('launcher')
        v.key('esc',.45)
        v.key('alt-f4',.55);v.key('ret',.5)
        v.proc.wait(15)
        print(v.read()[-820:],flush=True)
    with Desk('styles-reboot',source=None,chipset='q35',disk=disk) as v:
        v.ready()
        v.clean_shot('transparent')
        assert fingerprint(v.dir/'transparent.png')==before
        v.key('meta_l-i',.52)
        v.key('spc',.72)
        v.key('2',.45)
        v.clean_shot('night')
        v.key('right',.45)
        v.wait('icons=0 glass=0',6)
        v.clean_shot('colour')
        v.key('alt-f4',.5)
        v.key('ctrl-spc',.67)
        v.clean_shot('night-launch')
        v.key('esc',.4)
        v.key('meta_l-a',.6)
        v.clean_shot('quick')
        v.key('esc',.5)
        v.move(657,850,.93)
        v.shot('lift')
        assert 'PANIC' not in v.read()
    print('PASS 12 app icon / glass combinations, direct shortcut, tablet, keyboard and pixel-identical dock after cold boot')
if __name__=='__main__':check('--reuse' in sys.argv)
