"""A private PVA record survives cold boots with exact saved particle data."""
import hashlib,sys,shutil
from interact import Desk
from machine import WORK,OUT
from install import run
from PIL import Image
from dual import SYS

def snapshot(v,name):
    v.clean_shot(name)
    with Image.open(v.dir/(name+'.png')) as im:
        p=im.load()
        return hashlib.sha256(bytes(k for y in range(305,600,2) for x in range(432,980,2)
                                    for k in p[x,y][:3])).hexdigest()

def programs(v,n):
    v.launch('atöl')
    v.wait('Window open: Atölye',8)
    v.key('ctrl-k',.5);v.wait(f'Studio: storage records={n}',8)

def run_test():
    if '--reuse' not in sys.argv:run('sata',192,'records',['shift-p','r','u','v','a'])
    disk=WORK/'saved-app.raw'
    shutil.copyfile(WORK/'records-install.raw',disk)
    opts=dict(chipset='q35',source=None,disk=disk,mem=256)
    with Desk('records-save',efi=False,**opts) as v:
        v.ready();v.launch('kums');v.wait('Task first frame: CPL=3',8)
        v.key('spc',.4)
        v.key('delete',.6)
        empty=snapshot(v,'empty')
        v.key('3',.32);v.drag(548,391,923,428)
        v.key('2',.28);v.drag(606,356,778,362)
        expected=snapshot(v,'landscape')
        assert expected!=empty
        v.key('ctrl-s',.54)
        v.wait('PVA: saved record bytes=43852 persistent=1',7)
        v.wait('PruvaFS: saved generation=3',8)
        v.key('delete',.55)
        assert snapshot(v,'cleared')==empty
        v.key('ctrl-o',.52)
        assert snapshot(v,'reopened')==expected
        programs(v,1);v.clean_shot('records')
        v.key('delete',.33);v.wait('Studio: record in use',6)
        assert 'Task stopped' not in v.read()
    # Program content, not the user-visible filename, identifies a record.
    tag=hashlib.sha256((OUT/'programs/sand.pva').read_bytes()).digest()
    with disk.open('rb') as f:
        f.seek(133120*512)
        bank=f.read(16<<20)
        assert tag+b'Kumsal\0' in bank
    with Desk('records-load',efi=True,**opts) as v:
        v.ready();v.launch('kums');v.wait('Task first frame: CPL=3',8)
        assert 'PVA: loaded record bytes=43852' in v.read()
        assert snapshot(v,'rebooted')==expected
        v.key('alt-f4',.5);v.wait('Task released:',7)
        programs(v,1)
        v.key('delete',.42);v.clean_shot('ask')
        v.key('esc',.4)
        assert 'Studio: record deleted' not in v.read()
        v.key('delete',.4);v.key('ret',.55)
        v.wait('Studio: record deleted count=0')
        v.wait('PruvaFS: saved generation=4',10)
    with Desk('records-fresh',efi=False,**opts) as v:
        v.ready();programs(v,0)
        v.key('alt-f4',.4);v.launch('kums')
        v.wait('Task first frame: CPL=3',8)
        assert 'PVA: loaded record' not in v.read()
        assert 'Task stopped' not in v.read()
    print('PASS private PVA state, exact canvas across restore, BIOS/UEFI, package hash and confirmed deletion')

if __name__=='__main__':run_test()
