"""Drives the installer only inside emulated PCs on sparse disposable files."""
from machine import VM,WORK
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
import sys,time

def opts(bus,path):
    legacy=bus in ('ide','ide512e')
    args={'chipset':'pc' if legacy else 'q35','efi':not legacy}
    if bus in ('sata512e','ide512e'):
        args['extra']=['-drive',f'file={path},format=raw,if=none,id=dev512',
                       '-device','ide-hd,bus=ide.0,drive=dev512,logical_block_size=512,physical_block_size=4096']
    elif bus in ('nvme4k','virtio4k'):
        controller='nvme,serial=PRUVA4KN' if bus=='nvme4k' else 'virtio-blk-pci,disable-legacy=on'
        args['extra']=['-drive',f'file={path},format=raw,if=none,id=dev4k',
                       '-device',controller+',drive=dev4k,logical_block_size=4096,physical_block_size=4096']
    elif bus in ('virtio','virtio1'):
        mode=',disable-legacy=on' if bus=='virtio1' else ''
        args['extra']=['-drive',f'file={path},format=raw,if=none,id=vtest','-device','virtio-blk-pci,drive=vtest'+mode]
    elif bus=='nvme':
        args['extra']=['-drive',f'file={path},format=raw,if=none,id=nvtest','-device','nvme,drive=nvtest,serial=PRUVATEST']
    elif bus in ('ide','sata'):args['disk']=path
    else:raise ValueError('Unknown emulated drive: '+str(bus))
    return args
def run(bus,size_mib=128,label=None,profile=None,image=None):
    if bus in ('nvme4k','virtio4k') and size_mib==128:size_mib=384
    label=label or bus
    WORK.mkdir(exist_ok=True)
    path=WORK/(label+'-install.raw')
    with open(path,'wb') as f:f.truncate(size_mib<<20)
    start=time.monotonic()
    with VM('install-'+label,image=image,**opts(bus,path)) as v:
        v.wait('graphics ready',40)
        v.key('f2',.38)
        v.wait('SETUP disk selection')
        v.key('down',.38)
        v.shot('disk')
        v.key('ret',.38)
        v.wait('SETUP step=1')
        for k in (profile or ['d','e','n','apostrophe','z']):v.key(k,.16)
        v.shot('user',.5)
        v.key('ret',.3)
        v.wait('SETUP step=2')
        v.key('ret',.3)
        assert 'INSTALL preflight' not in v.read()
        v.key('spc',.4)
        v.shot('confirm')
        v.key('ret')
        v.wait('INSTALL preflight')
        v.shot('progress',1)
        v.wait('INSTALL complete',240 if bus in ('ide','ide512e') else 120)
        v.shot('complete',.5)
        print(bus,v.read()[-630:],time.monotonic()-start,flush=True)
        v.key('ret')
        v.proc.wait(10)
    with VM('installed-'+label,source=None,**opts(bus,path)) as v:
        v.wait('graphics ready',45)
        v.shot('desktop')
        print(bus,v.read()[-530:],flush=True)
        assert 'DESKTOP installed' in v.read()
        assert 'PruvaFS: mounted' in v.read()
    return path
if __name__=='__main__':
    with ThreadPoolExecutor(3) as pool:list(pool.map(run,sys.argv[1:] or ['sata','nvme','ide']))
