"""Real 4Kn guest installation, independently read native GPT, FAT32 and
FAT16. Damage only a disposable copy and verify a byte-exact recovery."""
import hashlib
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from interact import Desk
from install import opts, run
from machine import OUT, WORK
from maintain import approved

BLOCK=4096
RECOVERED='System: recovered from PRUVA.BAK'

def digest(path):
    with path.open('rb') as fp:
        return hashlib.file_digest(fp,'sha256').digest()

def partition_table(disk):
    length=disk.stat().st_size//BLOCK
    with disk.open('rb') as fp:
        mbr=fp.read(BLOCK)
        assert mbr[510:512]==b'\x55\xaa' and mbr[450]==0xee
        assert not any(mbr[:440]) and struct.unpack_from('<II',mbr,454)==(1,length-1)
        def read(block,count=1):
            fp.seek(block*BLOCK)
            data=fp.read(count*BLOCK)
            assert len(data)==count*BLOCK
            return data
        def check(pos,other,table):
            h=bytearray(read(pos))
            assert h[:8]==b'EFI PART' and not any(h[92:])
            assert struct.unpack_from('<QQQQ',h,24)==(pos,other,6,length-6)
            crc=struct.unpack_from('<I',h,16)[0]
            h[16:20]=b'\0'*4
            assert zlib.crc32(h[:92])==crc
            data=read(table,4)
            assert struct.unpack_from('<QIII',h,72)==(table,128,128,zlib.crc32(data))
            return h[56:72],data
        guid,raw=check(1,length-1,2)
        assert check(length-1,1,length-5)==(guid,raw)
        ids=set()
        positions={}
        last=5
        for i in range(128):
            e=raw[i*128:(i+1)*128]
            if not any(e):
                assert not any(raw[i*128:])
                break
            assert any(e[:16]) and e[16:32] not in ids
            ids.add(e[16:32])
            first,end=struct.unpack_from('<QQ',e,32)
            title=e[56:].decode('utf-16le').rstrip('\0')
            assert title not in positions and first%256==0 and last<first<end<=length-6
            positions[title]=(first*BLOCK,(end-first+1)*BLOCK)
            last=end
        assert last==length-6 and positions['Pruva EFI']==(1<<20,272<<20)
        assert positions['Pruva Data']==(273<<20,32<<20)
        assert positions['Pruva Paylasim'][0]==305<<20
        return guid,positions

def extract(disk,offset,filename):
    return subprocess.check_output(['mtype','-i',f'{disk}@@{offset}','::/'+filename])

def check(disk):
    guid,parts=partition_table(disk)
    with tempfile.TemporaryDirectory(dir=WORK) as td, disk.open('rb') as fp:
        for title in ['Pruva EFI','Pruva Paylasim']:
            start,size=parts[title]
            fp.seek(start)
            sector=fp.read(BLOCK)
            assert struct.unpack_from('<H',sector,11)[0]==BLOCK
            part=Path(td)/'part.fat'
            with part.open('wb') as out:
                fp.seek(start)
                for at in range(0,size,1<<20):out.write(fp.read(min(1<<20,size-at)))
            subprocess.run(['fsck.fat','-n',part],check=True)
        esp=parts['Pruva EFI'][0]
        notices=extract(disk,esp,'LISANS.TXT')
        assert notices==(OUT/'LISANS.TXT').read_bytes()
        loader=extract(disk,esp,'EFI/BOOT/BOOTX64.EFI')
        assert loader.rstrip(b'\0')==(OUT/'BOOTX64.EFI').read_bytes().rstrip(b'\0')
        system=extract(disk,esp,'PRUVA.SYS')
        assert len(system)==24<<20 and system==extract(disk,esp,'PRUVA.BAK')
        assert system[48:64]==guid and zlib.crc32(system[:76])==struct.unpack_from('<I',system,76)[0]
        length=struct.unpack_from('<I',system,4)[0]
        assert zlib.crc32(system[512:length])==struct.unpack_from('<I',system,72)[0]
        fp.seek(esp)
        vbr=fp.read(BLOCK)
        fatsize=struct.unpack_from('<I',vbr,36)[0]
        reserved=struct.unpack_from('<H',vbr,14)[0]
        primary=esp+(reserved+2*fatsize+3)*BLOCK
        fp.seek(primary)
        assert fp.read(512)==system[:512]
    print('PASS',disk.name,'independent GPT and both FAT volumes, EFI, notices, SYS and BAK',flush=True)
    return primary,parts['Pruva Paylasim'][0]

def exercise(bus,reuse,inspect_only):
    src=WORK/(bus+'-install.raw') if reuse else run(bus,384)
    primary,share=check(src)
    if inspect_only:return
    with tempfile.TemporaryDirectory(dir=WORK) as td:
        disk=Path(td)/'private.raw'
        shutil.copyfile(src,disk)
        name='native-'+bus
        stem='yaz ışığı'
        with Desk(name+'-save',source=None,**opts(bus,disk)) as v:
            v.ready();v.wait('DESKTOP installed',6)
            assert 'block=4096' in v.read()
            v.key('meta_l-e',.52);v.key('home',.23);v.key('ret',.36)
            v.key('home',.22);v.key('f2',.45);v.text(stem+'.txt')
            v.key('ret',.45);v.key('alt-f4',.46)
            v.launch('aktar');v.key('2',.42)
            for i in range(1,4):
                v.key('ret',.35);v.key('ret',.35);v.wait(f'Exchange: exported PRV{i:05d}.TXT',8)
            v.key('1',.53);v.wait('Exchange: FAT16 source=0 entries=3',8)
            v.clean_shot('export')
            v.wait('PruvaFS: saved',8)
        for i in range(1,4):
            filename=stem+('' if i==1 else f' ({i})')+'.txt'
            content=extract(disk,share,filename)
            assert b'Pruva' in content and content==extract(disk,share,f'PRV{i:05d}.TXT')
        expected=digest(disk)
        with disk.open('r+b') as fp:
            fp.seek(primary);b=fp.read(1);fp.seek(primary);fp.write(bytes([b[0]^1]))
        with Desk(name+'-recover',source=None,**opts(bus,disk)) as v:
            v.ready();assert RECOVERED in v.read()
            v.key('meta_l-i',.5);v.wait('Window open: Ayarlar')
            v.key('6',.5);v.key('f8')
            v.wait('Service: ready primary=0 backup=1 actions=1',15)
            approved(v,'r',1)
            assert 'PANIC' not in v.read()
        assert digest(disk)==expected
        with Desk(name+'-cold',source=None,**opts(bus,disk)) as v:
            v.ready();assert RECOVERED not in v.read() and 'PruvaFS: mounted' in v.read()
            v.launch('aktar');v.wait('Exchange: FAT16 source=0 entries=3',10)
            v.clean_shot('after')
        check(disk)
    print('PASS',bus,'4Kn, persisted export, cold fallback, explicit consent, full disk SHA-256 restored',flush=True)

if __name__=='__main__':
    for bus in [b for b in sys.argv if b in ('nvme4k','virtio4k')] or ['nvme4k','virtio4k']:
        exercise(bus,'--reuse' in sys.argv,'--inspect' in sys.argv)
