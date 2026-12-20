"""Read a PVB1 captured from the real guest, then restore it on another PC.
All passwords in these disposable fixtures are test inputs, never defaults.
"""
from cryptography.hazmat.primitives.ciphers.aead import ChaCha20Poly1305
import hashlib,shutil,struct,subprocess,sys
from install import run
from interact import Desk
from machine import WORK
from exchange import SHARE,digest
import private

FOLDER=WORK/'backup-files'
SOURCE=WORK/'pvb-install.raw'
TARGET=WORK/'pvb-locked.raw'
PASSWORD='Kıyı 12 defter'
MESSAGE='Gelecek yıla not\nİğneada, ışık ve deniz.'
BYTES=(b'Pruva test data.'+bytes(range(256)))*15000+b'1234'

def verify(data,password=PASSWORD):
    assert len(data)%65536==0
    plain=bytearray()
    nonces=set()
    for i,at in enumerate(range(0,len(data),65536)):
        seg=data[at:at+65536]
        magic,rounds,root,count,index=struct.unpack_from('<8sIIII',seg)
        assert magic==b'PRUVAPB1' and rounds==600000 and count==len(data)//65536 and index==i
        if not i:
            identity=seg[24:56]
            cipher=ChaCha20Poly1305(hashlib.pbkdf2_hmac('sha256',password.encode(),seg[24:40],rounds))
        assert seg[24:56]==identity and seg[68:80] not in nonces
        nonces.add(seg[68:80])
        plain+=cipher.decrypt(seg[68:80],seg[96:]+seg[80:96],seg[:68])
    assert password.encode() not in plain and password.encode() not in data
    print('PASS PVB1 interop',len(nonces),'records',root,'bytes per tree',flush=True)
    return plain

def card(file,name):
    path=FOLDER/(name+'.img')
    with path.open('wb') as f:f.truncate(32<<20)
    subprocess.run(['mkfs.fat','-F','16','-n',name.upper(),path],check=True)
    subprocess.run(['mcopy','-i',path,file,'::/'],check=True)
    return path

def options(stick):
    return ['-drive',f'file={stick},format=raw,id=input1,if=none,readonly=on',
        '-device','usb-storage,id=reader,drive=input1,bus=xhci.0']

def screen(v):
    v.key('meta_l-i',.5);v.wait('Window open: Ayarlar')
    v.key('6',.42);v.shot('storage')
    v.key('f9',.55);v.wait('Backup: open')
    v.clean_shot('screen')

def create():
    binary=FOLDER/'Ölçüm.bin'
    binary.write_bytes(BYTES)
    stick=card(binary,'kiyi')
    original=digest(stick)
    disk=FOLDER/'primary.raw'
    shutil.copyfile(SOURCE,disk)
    with Desk('backup-save',source=None,chipset='q35',disk=disk,mem=256,extra=options(stick)) as v:
        v.ready()
        v.launch('aktar')
        v.wait('Exchange: FAT16 source=0 entries=1')
        v.key('ret',.27)
        v.wait('Exchange: imported type=8',35)
        v.key('alt-f4',.4)
        v.key('meta_l-n',.45);v.key('ctrl-n',.5)
        v.wait('Window open: Notlar arg=10',6)
        v.text(MESSAGE);v.key('ctrl-s',.4)
        v.key('alt-f4',.4)
        screen(v)
        v.key('1',.3);v.text(PASSWORD);v.key('ret',.28)
        v.text('test');v.key('ret',.35);v.shot('mismatch')
        assert 'Backup: export' not in v.read()
        v.text(PASSWORD)
        v.clean_shot('password')
        v.key('ret',.3)
        v.wait('Backup: export files=',10)
        v.shot('working')
        v.wait('Backup: exported bytes=',125)
        v.clean_shot('saved')
        assert PASSWORD not in v.read() and MESSAGE not in v.read()
        print(v.read()[-410:],flush=True)
    assert digest(stick)==original
    data=subprocess.check_output(['mtype','-i',f'{disk}@@{SHARE}','::/PRV00001.PVB'])
    assert MESSAGE.encode() not in data and BYTES[:200] not in data
    plain=verify(data)
    assert MESSAGE.encode() in plain and BYTES in plain
    (FOLDER/'Pruva.pvb').write_bytes(data)

def unlock(v):
    v.ready();v.wait('PruvaFS: locked',5)
    v.text(private.secret);v.key('ret',.35)
    v.wait('Session: unlocked',110)
    assert 'DESKTOP installed' in v.read() and private.secret not in v.read()

def restore():
    stick=card(FOLDER/'Pruva.pvb','deniz')
    original=digest(stick)
    disk=FOLDER/'restored.raw'
    shutil.copyfile(TARGET,disk)
    before=digest(disk)
    with Desk('backup-restore',chipset='q35',disk=disk,source=None,efi=True,extra=options(stick),mem=256) as v:
        unlock(v);screen(v)
        v.key('2',.4);v.wait('Backup: media=0 folders and backups=1')
        v.clean_shot('files')
        v.key('ret',.36)
        v.text(PASSWORD);v.key('ret',.36)
        v.wait('Backup: verifying bytes=',8)
        v.shot('verify')
        v.wait('Backup: verified files=',140)
        v.clean_shot('verified')
        v.key('ret',.4)
        assert 'Backup: restoring' not in v.read() and before==digest(disk)
        v.key('spc',.45);v.shot('consent');v.key('ret',.34)
        v.wait('Backup: restored files=',60)
        v.clean_shot('restored')
        assert PASSWORD not in v.read() and 'cipher=1' in v.read()
        print(v.read()[-500:],flush=True)
        v.key('ret',.45);v.proc.wait(12)
    assert digest(stick)==original
    with disk.open('rb') as f:
        for blob in iter(lambda:f.read(1<<20),b''):
            assert BYTES[:160] not in blob and MESSAGE.encode() not in blob
    with Desk('backup-reboot',chipset='q35',source=None,disk=disk,mem=256) as v:
        unlock(v)
        assert 'generation=3' in v.read()
        v.launch('ölçüm');v.wait('Inspect: id=',8)
        v.key('f5',.4)
        v.wait('Inspect: SHA256 '+hashlib.sha256(BYTES).hexdigest(),50)
        v.clean_shot('hash')
        v.key('esc',.4)
        v.launch('yeni not')
        v.wait('Window open: Notlar arg=10',7)
        v.clean_shot('restored-note')
        v.key('alt-f4',.4)
        v.launch('aktar')
        v.wait('Window open: Aktarım',6)
        v.key('2',.35);v.key('end',.35)
        v.key('ret',.3);v.key('ret',.5)
        v.wait('Exchange: exported PRV00001.TXT',6)
        assert 'PANIC' not in v.read()
    assert subprocess.check_output(['mtype','-i',f'{disk}@@{SHARE}','::/PRV00001.TXT']).decode()==MESSAGE
    print("PASS encrypted restore, separate login, explicit consent, read-only USB, independent cold boot, text and file digest")

if __name__=='__main__':
    WORK.mkdir(exist_ok=True);FOLDER.mkdir(exist_ok=True)
    if '--reuse' not in sys.argv:
        run('sata',256,'pvb')
        private.extended=True;private.path=TARGET
        private.setup();private.verify(2)
    if '--restore' not in sys.argv:create()
    restore()
