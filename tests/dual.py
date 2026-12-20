"""Exercise both x86 loaders and the recovery workflow on disposable disks."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from machine import WORK, VM
from install import run
from interact import Desk
from media import crc
import struct, sys, time, re, subprocess, tempfile, hashlib, shutil

SIZE = 24 << 20
SYS = 4131 * 512
BAK = SYS + SIZE
DATA = 133120 * 512
RECOVERED = 'System: recovered from PRUVA.BAK'

def digest(path, offset=0, limit=None):
    with open(path,'rb') as f:
        f.seek(offset)
        return hashlib.sha256(f.read() if limit is None else f.read(limit)).digest()

def validate(source):
    with open(source,'rb') as f, tempfile.TemporaryDirectory(dir=WORK) as d:
        f.seek(512+56)
        uid=f.read(16)
        f.seek(34*512+32)
        assert f.read(16)==uid
        f.seek(34*512+60)
        assert f.read(4)==b'PAR2'
        esp=Path(d)/'esp.img'
        f.seek(2048*512)
        esp.write_bytes(f.read(64<<20))
        subprocess.run(['fsck.fat','-n',esp],check=True)
        for lba,name in [(SYS,'SYS'),(BAK,'BAK')]:
            f.seek(lba)
            b=f.read(SIZE)
            assert b==subprocess.check_output(['mtype','-i',esp,'::/PRUVA.'+name])
            assert b[48:64]==uid
            n=struct.unpack_from('<I',b,4)[0]
            assert 32768<n<=len(b) and not n%512 and not any(b[n:])
            assert (crc(b[512:n]),crc(b[:76]))==struct.unpack_from('<II',b,72)
        f.seek(SYS)
        assert b==f.read(SIZE)
    print('GPT UUID, FAT32, stage identity, two independent boot files and CRCs: PASS',flush=True)

def flip(path,off):
    with open(path,'r+b') as f:
        f.seek(off)
        b=f.read(1)[0]
        f.seek(off)
        f.write(bytes([b^1]))

def fail(v,efi):
    if efi:
        v.wait('bozuk ortam',40)
    else:
        end=time.monotonic()+30
        while time.monotonic()<end:
            raw=v.hmp('xp/320hx 0xb8000')
            s=''.join(chr(int(x,16)&255) for x in re.findall(r'0x([0-9a-fA-F]{4})\b',raw))
            if 'bozuk ortam' in s: break
            time.sleep(.2)
        else: raise AssertionError(s)
    assert 'PRUVA kernel' not in v.read()
    v.shot('stopped')

def case(src,efi,kind):
    name=f'dual-{("uefi" if efi else "bios")}-{kind}'
    target=WORK/(name+'.raw')
    shutil.copyfile(src,target)
    try:
        if kind!='normal':
            flip(target,(BAK if kind=='reserve' else SYS)+(4 if kind=='header' else 45512))
        if kind=='both':flip(target,BAK+45512)
        start=digest(target)
        opts=dict(chipset='q35',efi=efi,source=None,disk=target)
        with Desk(name,**opts) as v:
            if kind=='both':fail(v,efi)
            else:
                v.ready()
                assert 'PruvaFS: mounted' in v.read(),v.read()
                assert 'DESKTOP installed' in v.read()
                assert (RECOVERED in v.read())==(kind not in ('reserve','normal'))
                v.clean_shot('desktop')
        assert start==digest(target),'boot altered disk'
        print(name,'PASS',flush=True)
    finally:target.unlink(missing_ok=True)
if __name__=='__main__':
    src=WORK/'dual-install.raw'
    if '--reuse' not in sys.argv:run('sata',192,'dual',['shift-p','r','u','v','a'])
    validate(src)
    with ThreadPoolExecutor(2) as pool:
        jobs=[pool.submit(case,src,efi,kind) for kind in ['header','body','both','normal','reserve'] for efi in [False,True]]
        for j in jobs:j.result()
