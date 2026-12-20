"""Selections, cancellation, unplug and atomic publication of USB folders."""
from exfat import fixture, DATA, PARTIAL, digest
from machine import WORK
from interact import Desk
from install import run
import hashlib,shutil,sys

def main():
    if '--reuse' not in sys.argv:run('sata',256,'collection')
    disk=WORK/'collection-live.raw'
    shutil.copyfile(WORK/'collection-install.raw',disk)
    path,_=fixture(128,'collection-files')
    before=digest(path)
    opts=['-smp','3','-drive',f'file={path},format=raw,readonly=on,if=none,id=card',
          '-device','usb-storage,id=usbcard,drive=card,bus=xhci.0']
    with Desk('collection',source=None,chipset='q35',disk=disk,extra=opts) as v:
        v.ready();v.launch('aktar')
        v.wait('Exchange: exFAT source=0 entries=1 depth=0',12)
        v.key('ctrl-ret',.26);v.wait('Exchange: group scanned items=5',16)
        v.key('esc',.45);v.wait('Exchange: cancelled',8)
        assert 'group published' not in v.read()
        v.key('esc',.21);v.key('ctrl-a',.4);v.clean_shot('select-all')
        v.key('ret',.28)
        v.wait('Exchange: group published items=5 root=9',60)
        v.wait('PruvaFS: saved generation=3',12)
        v.clean_shot('copied')
        v.key('ret',.5);v.wait('entries=4 depth=1',12)
        v.key('spc',.23);v.key('down',.23);v.key('down',.23);v.key('spc',.34)
        v.clean_shot('select-two');v.key('ret',.28)
        v.wait('Exchange: group published items=3 root=14',35)
        v.wait('PruvaFS: saved generation=4',10)
        v.key('ctrl-a',.3);pos=len(v.read());v.key('ret',.2)
        v.wait('Exchange: group scanned items=5',10,pos)
        v.call('device_del',id='usbcard')
        v.wait('USB released',10,pos)
        v.clean_shot('removed')
        assert 'group published' not in v.read()[pos:] and 'PANIC' not in v.read()
        print('PASS cancellation, whole folder, subset and unplug',flush=True)
    assert before==digest(path)
    with Desk('collection-cold',source=None,efi=True,chipset='q35',disk=disk,extra=['-smp','4']) as v:
        v.ready();v.wait('generation=4 ',5)
        for name,item,content in [('Ada Arşivi/Gözlem.bin',11,DATA),('Kıyı/Aralık.bin',16,PARTIAL)]:
            v.key('meta_l-e',.45);v.key('ctrl-l',.3);v.text('/Belgeler/'+name+'\n')
            v.wait(f'Inspect: id={item}',8)
            v.key('f5',.3);v.wait('Inspect: SHA256 '+hashlib.sha256(content).hexdigest(),32)
            v.key('alt-f4',.55)
        v.key('meta_l-e',.55);v.key('ctrl-l',.4);v.text('/Belgeler/Ada Arşivi\n')
        v.wait('Files: location id=9 folder=1',6);v.clean_shot('imported')
        assert 'PANIC' not in v.read()
        print('PASS both cold directory trees and independent digests',flush=True)
if __name__=='__main__':main()
