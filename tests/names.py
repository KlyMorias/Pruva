"""VFAT Turkish names, repeated export without overwrite, independent reader."""
import shutil,subprocess,sys
from machine import WORK
from interact import Desk
from install import run
from exchange import SHARE

def test(reuse=False):
    if not reuse:run('sata')
    disk=WORK/'names-system.raw'
    shutil.copyfile(WORK/'sata-install.raw',disk)
    stem='yaz ışığı'
    # The first LFN occupies exactly thirteen UTF-16 code units.
    assert len(stem+'.txt')==13
    with Desk('share-names',source=None,disk=disk,chipset='q35') as v:
        v.ready();v.key('meta_l-e',.53);v.key('home',.28);v.key('ret',.31)
        v.key('home',.23);v.key('f2',.4);v.text(stem+'.txt')
        v.key('ret',.45);v.key('alt-f4',.45)
        v.launch('aktar');v.key('2',.39)
        for i in range(1,15):
            v.key('ret',.28);v.key('ret',.35)
            v.wait(f'Exchange: exported PRV{i:05d}.TXT',6)
        v.key('1',.55)
        v.wait('Exchange: FAT16 source=0 entries=14',6)
        v.clean_shot('names')
        assert 'PANIC' not in v.read()
    path=str(disk)+'@@'+str(SHARE)
    part=WORK/'names-share.fat'
    with disk.open('rb') as f:
        f.seek(SHARE);part.write_bytes(f.read(28<<20))
    subprocess.run(['fsck.fat','-nv',part],stdout=subprocess.DEVNULL,check=True)
    def read(name):
        return subprocess.check_output(['mtype','-i',path,'::/'+name])
    listing=subprocess.check_output(['mdir','-b','-i',path,'::/']).decode('utf-8')
    print(listing,flush=True)
    canonical=read('PRV00001.TXT')
    assert b'Pruva' in canonical
    for i in range(1,15):
        filename=stem+('' if i==1 else f' ({i})')+'.txt'
        assert filename in listing
        assert canonical==read(filename)==read(f'PRV{i:05d}.TXT')
    print('PASS 14 Turkish VFAT names, duplicate numbering, 8.3 aliases, contents and fsck.fat')
if __name__=='__main__':test('--reuse' in sys.argv)
