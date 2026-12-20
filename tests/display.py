"""Change coordinate spaces on a running PC and verify pointer + persistence."""
import shutil,sys
from machine import WORK
from interact import Desk
from install import run

def test(reuse=False):
    if not reuse:run('sata',192,'scale-vm',['shift-p','r','u','v','a'])
    disk=WORK/'resized-system.raw'
    shutil.copyfile(WORK/'scale-vm-install.raw',disk)
    with Desk('display-scale',source=None,disk=disk,chipset='q35') as v:
        v.ready()
        assert (v.w,v.h)==(1440,900)
        v.key('meta_l-e',.44);v.key('meta_l-right',.39)
        v.key('meta_l-i',.52);v.key('9',.42)
        v.clean_shot('display')
        v.key('right',.72)
        v.wait('Display: scale=125 logical=1152x720 hardware=1440x900',6)
        v.key('spc',.52);v.wait('Pointer: size=39',5)
        v.clean_shot('quarter')
        v.key('right',.72)
        v.wait('Display: scale=150 logical=960x600',6)
        v.key('spc',.47);v.key('c',.49)
        v.wait('Pointer: size=54',5)
        v.move(947,507,.76);v.shot('half')
        v.key('alt-f4',.54)
        v.wait('Window closed: Ayarlar',6)
        v.clean_shot('snapped')
        v.click(477,840,delay=.61)
        v.shot('pointer')
        # At 960x600 the compact bar has a 49 unit pitch and the third
        # pinned shortcut is Notes. Use the logical centre of the slot.
        v.click(round(382*1.5),round(562*1.5),delay=.72)
        v.wait('Window open: Notlar',5)
        v.key('alt-f4',.46)
        v.key('meta_l-d',.59)
        v.key('alt-f4',.67);v.key('ret',.56)
        v.proc.wait(15)
    with Desk('display-resume',source=None,disk=disk,chipset='q35',efi=True) as v:
        v.ready();v.wait('Display: scale=150 cursor=54 contrast=1',5)
        v.key('meta_l-ctrl-0',.72)
        v.wait('Display: scale=100 logical=1440x900',6)
        v.click(987,841,delay=.56)
        v.wait('Window open: Ayarlar',5)
        v.key('9',.5)
        v.clean_shot('restored')
        assert 'PANIC' not in v.read()
    print('PASS display scaling, cursor size, contrast, absolute input, snap, BIOS/UEFI reboot')
if __name__=='__main__':test('--reuse' in sys.argv)
