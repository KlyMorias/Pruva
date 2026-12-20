from machine import VM,WORK
from install import run, opts
from pathlib import Path
import time, shutil
import sys

def persist(bus,create=True):
    if create: run(bus)
    path=WORK/(bus+'-install.raw')
    def installed(label):return VM('persistence-'+bus+label,source=None,**opts(bus,path))
    with installed('write') as v:
        v.wait('DESKTOP installed',45)
        v.wait('graphics ready')
        v.key('meta_l-n',.55);v.wait('Window open: Notlar')
        v.key('ctrl-n',.4);v.wait('arg=9')
        for k in ['shift-p','r','u','v','a','spc','2','0','2','6','ret','semicolon','i','bracket_left','dot','comma','bracket_right']:
            v.key(k,.105)
        v.key('ctrl-s',.8)
        v.wait('PruvaFS: saved')
        print(v.read()[-450:],flush=True)
        v.shot('saved')
    with installed('read') as v:
        v.wait('graphics ready',45)
        assert 'DESKTOP installed' in v.read()
        assert 'generation=2 ' not in v.read()
        v.key('ctrl-spc',.5)
        for k in ['y','e','n','apostrophe']:v.key(k,.12)
        v.key('ret',.6)
        v.wait('Window open: Notlar arg=9',8)
        v.shot('restored')
        print('Mounted after reboot',v.read()[-300:],flush=True)
    data=path.read_bytes()
    assert 'Pruva 2026\nşığçöü'.encode() in data,'text not present in filesystem'
    assert b'deniz' in data,'installed profile missing'
    print('PASS persistent Turkish text on',bus,flush=True)
if __name__=='__main__':persist(sys.argv[1] if len(sys.argv)>1 else 'sata')
