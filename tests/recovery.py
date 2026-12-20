"""Corrupt one metadata copy and then both on a disposable VM disk clone."""
from machine import VM,WORK
from install import opts
from persistence import persist
from safety import digest
from concurrent.futures import ThreadPoolExecutor
import struct,shutil,sys

def examine(both):
    src=WORK/'sata-install.raw'
    path=WORK/('both-corrupt.raw' if both else 'latest-corrupt.raw')
    assert src.is_file() and not path.is_symlink()
    shutil.copyfile(src,path)
    with path.open('r+b') as f:
        def version(offset):
            f.seek(offset)
            name,abi,length,generation=struct.unpack('<8sIIQ',f.read(24))
            assert name==b'PRUVAFS1' and abi==1
            return generation
        banks=[(133120+i*32768)*512 for i in range(2)]
        versions=list(map(version,banks));current=versions.index(max(versions))
        for i,offset in enumerate(banks):
            if not both and i!=current:continue
            f.seek(offset+512+17)
            old=f.read(1)[0];f.seek(-1,1);f.write(bytes([old^0x80]))
    before=digest(path)
    with VM('recover-'+('none' if both else 'one'),source=None,**opts('sata',path)) as v:
        v.wait('graphics ready',52)
        if both:
            assert 'RAM session (disk not mounted)' in v.read()
            assert 'DESKTOP live' in v.read()
        else:
            assert 'recovered=1' in v.read() and 'generation='+str(min(versions)) in v.read()
            assert 'DESKTOP installed' in v.read()
        v.shot('desktop',.5)
        v.key('meta_l-e',.5)
        v.wait('Window open: Dosyalar',5)
    assert digest(path)==before
    print('PASS unmodified',path.name, 'RAM fallback' if both else 'previous snapshot')
if __name__=='__main__':
    if '--existing' not in sys.argv:persist('sata')
    with ThreadPoolExecutor(2) as pool:list(pool.map(examine,[True,False]))
