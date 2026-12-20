"""Appearance during installation, cancellation and a real cold boot."""
from interact import Desk
from machine import WORK
from styles import fingerprint

def test():
    disk=WORK/'appearance.raw'
    with disk.open('wb') as f:f.truncate(160<<20)
    with Desk('profile-style',source='iso',chipset='q35',efi=True,disk=disk) as v:
        v.ready()
        v.key('ret',.55)
        v.clean_shot('original')
        before=fingerprint(v.dir/'original.png')
        for repeat in [False,True]:
            mark=len(v.read())
            v.key('f2',.43)
            v.wait('SETUP disk selection',5,mark)
            v.key('down',.34);v.key('ret',.42)
            v.wait('SETUP step=1',5,mark)
            v.key('tab',.16);v.key('tab',.2);v.key('spc',.38)
            for i in range(3):v.key('f6',.27)
            v.key('f7',.54)
            v.wait('SETUP appearance icons=3 glass=1',4,mark)
            if not repeat:
                v.clean_shot('person')
                v.key('esc',.35);v.key('esc',.62)
                v.clean_shot('cancelled')
                assert fingerprint(v.dir/'cancelled.png')==before
                assert 'INSTALL preflight' not in v.read()
        v.key('ret',.38);v.key('spc',.4);v.key('ret')
        v.wait('INSTALL complete',95)
        v.key('ret',.43);v.proc.wait(10)
    with Desk('profile-style-reboot',source=None,chipset='q35',efi=False,disk=disk) as v:
        v.ready()
        assert 'Desktop style: dark=1 icons=3 glass=1' in v.read()
        v.key('meta_l-shift-i',.6);v.clean_shot('first-boot')
        print(v.read()[-385:])
    print('PASS personalization, live preview, cancel restores original, EFI install, BIOS cold boot, persisted dark transparent frosted style')
if __name__=='__main__':test()
