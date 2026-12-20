"""Install the multi-profile layout. Validate separate desktops and disk
contents on real q35 BIOS and UEFI virtual machines (disposable fixtures)."""
import struct,sys,zlib,hashlib,subprocess
from cryptography.hazmat.primitives.ciphers.aead import ChaCha20Poly1305
from machine import WORK
from interact import Desk
from exchange import digest

DISK=WORK/'profiles.raw'
PASS='yelken ve harita 25'
FIRST='Ana profil günlüğü'
SECOND='İpek için bir not'

def vm(name,efi=False,install=False):
    return Desk('profiles-'+name,chipset='q35',source='iso' if install else None,
        efi=efi,disk=DISK,mem=256)

def setup():
    with DISK.open('wb') as image:image.truncate(256<<20)
    with vm('setup',True,True) as v:
        v.ready();v.key('f2',.52)
        v.key('down',.45);v.key('ret',.4)
        v.wait('SETUP step=1',8)
        v.text('Deniz',.15);v.key('ret',.6)
        v.wait('SETUP step=2',8)
        v.key('spc',.22);v.key('f4',.45)
        v.wait('SETUP profile slots=2',8)
        v.key('ret',.4)
        assert 'INSTALL preflight' not in v.read()
        v.clean_shot('confirm')
        v.key('spc',.45);v.key('ret',.3)
        v.wait('INSTALL complete',115)
        v.key('ret',.5);v.proc.wait(12)
    with DISK.open('rb') as f:
        f.seek(512)
        hdr=f.read(512);parts=f.read(16384)
        assert zlib.crc32(parts)==struct.unpack_from('<I',hdr,88)[0]
        f.seek(-33*512,2);assert f.read(16384)==parts
        last=0
        for i in range(5):
            start,end=struct.unpack_from('<QQ',parts,i*128+32)
            assert start>last and end>start
            last=end
            print(i+1,start,end,parts[i*128+56:(i+1)*128].decode('utf-16le').rstrip('\0'),flush=True)
        assert last==256*2048-34 and not any(parts[5*128:])
    print('PASS multi-profile install with explicit approval reset',flush=True)

def note(v,text):
    v.key('meta_l-n',.55);v.key('ctrl-n',.56)
    v.wait('Window open: Notlar arg=9',8)
    v.text(text);pos=len(v.read())
    v.key('ctrl-s',.4)
    v.wait('PruvaFS: saved',8,pos)
    v.key('alt-f4',.38)

def create():
    with vm('manage') as v:
        v.ready();v.wait('DESKTOP installed',6)
        note(v,FIRST)
        v.key('meta_l-i',.45);v.key('3',.5);v.shot('desktop')
        v.key('f9',.48);v.wait('Profiles: settings slots=2')
        v.clean_shot('list')
        v.key('2',.4);v.wait('Profiles: preparing=2')
        v.text('İpek');v.key('tab',.2);v.text(PASS);v.key('tab',.2)
        v.text('fark');v.key('ret',.4);v.shot('warning')
        v.text(PASS);v.clean_shot('new')
        v.key('ret',.4)
        v.wait('Profiles: created=2 snapshots=2',120)
        v.clean_shot('ok')
        assert PASS not in v.read() and 'İpek' not in v.read()
        v.key('ret',.4);v.shot('after')
        v.key('r',.4);v.shot('switch')
        v.key('ret',.45);v.proc.wait(12)
    print('PASS secondary account, hidden name, independent password, controlled restart',flush=True)

def roots():
    with DISK.open('rb') as image:
        image.seek(1024+4*128+32)
        secondary=struct.unpack('<Q',image.read(8))[0]
        image.seek(133120*512)
        primary=image.read(32<<20)
        image.seek(secondary*512)
        raw=image.read(32<<20)
        assert FIRST.encode() in primary and SECOND.encode() not in primary
        assert all(p.encode() not in raw for p in [FIRST,SECOND,PASS,'İpek'])
        newest=0
        for i in [0,1]:
            header=bytearray(raw[i<<24:(i<<24)+512])
            magic,version,root,gen=struct.unpack_from('<8sIIQ',header)
            assert magic==b'PRUVAFS2' and version==2
            n=struct.unpack_from('<I',header,40)[0]
            key=hashlib.pbkdf2_hmac('sha256',PASS.encode(),header[56:72],600000)
            start=(i<<24)+512
            header[52:56]=bytes(4)
            total=((root+511)//512+(n+511)//512)*512
            decoded=ChaCha20Poly1305(key).decrypt(bytes(header[72:84]),raw[start:start+total]+header[496:],bytes(header[:496]))
            assert decoded.startswith('İpek\0'.encode()) and FIRST.encode() not in decoded
            if gen>newest:newest=gen;latest=decoded
        return hashlib.sha256(primary).digest(),latest

def login(v,verify=False):
    v.ready()
    v.wait('Profiles: chooser slots=2',6)
    assert 'DESKTOP' not in v.read()
    if verify:
        v.clean_shot('chooser');before=digest(DISK);v.key('2',.56)
        v.wait('Profiles: selected=2')
        v.key('f6',.55)
        assert v.read().count('Profiles: chooser slots=2')==2
        v.key('right',.4);v.clean_shot('selected')
        v.key('ret',.38)
        v.wait('Session: boot locked')
        v.text('other password');v.key('ret',.4)
        v.wait('authentication failed',120);v.shot('invalid',1.7)
        assert 'DESKTOP' not in v.read() and digest(DISK)==before
    else:v.key('2',.48)
    v.wait('PruvaFS: locked (encrypted) profile=2',5)
    v.text(PASS);v.key('ret',.36);v.wait('Session: unlocked',110)
    assert PASS not in v.read() and 'DESKTOP installed' in v.read()

def switch():
    keep,decoded=roots()
    assert SECOND.encode() not in decoded
    with vm('second',True) as v:
        login(v,True)
        note(v,SECOND)
        v.key('meta_l-i',.5);v.key('2',.4);v.key('right',.5)
        v.wait('Appearance: icons=1')
        v.key('3',.43);v.key('f9',.5)
        v.wait('Profiles: settings slots=2')
        v.key('1');v.key('2');v.clean_shot('no-create')
        assert 'Profiles: preparing' not in v.read()
        v.key('esc',.4);v.key('alt-f4',.4)
        v.key('meta_l-l',.5);v.shot('lock')
        v.key('f6',.4)
        assert v.read().count('Profiles: chooser slots=2')==2
    primary,second=roots()
    assert keep==primary and SECOND.encode() in second
    with vm('primary') as v:
        v.ready();v.wait('Profiles: chooser slots=2')
        v.key('1',.5);v.wait('DESKTOP installed')
        assert 'icons=0' in v.read()
        v.launch('yeni not');v.wait('Window open: Notlar arg=9')
        v.clean_shot('primary')
    with vm('return') as v:
        login(v)
        assert 'icons=1' in v.read()
        v.launch('yeni not');v.wait('Window open: Notlar arg=9')
        v.clean_shot('secondary')
    assert keep==roots()[0]
    print('PASS independent profile notes, appearance, sealed names, password rejection, locked switch and both firmwares')

if __name__=='__main__':
    WORK.mkdir(exist_ok=True)
    if '--switch' not in sys.argv:setup();create()
    switch()
