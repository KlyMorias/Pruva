"""Exercise a real open session, verified password rotation, a one-minute
inactivity lock while selecting a screen region, and another EFI login."""
from machine import WORK
from interact import Desk
from exchange import digest
import private as src
import struct,hashlib,shutil,sys
from cryptography.hazmat.primitives.ciphers.aead import ChaCha20Poly1305

CLEAN=WORK/'security-clean.raw'
DISK=WORK/'security-test.raw'
REPLACEMENT='Sahil ve İzmir 35'
OLD=src.secret
NOTE='Korunan belgeler'

def confirm_disk():
    with DISK.open('rb') as f:
        for i in range(2):
            f.seek((133120+32768*i)*512)
            h=bytearray(f.read(512))
            assert h[:8]==b'PRUVAFS2' and h[89]==1
            key=hashlib.pbkdf2_hmac('sha256',REPLACEMENT.encode(),h[56:72],600000)
            cipher=ChaCha20Poly1305(key)
            size=struct.unpack_from('<I',h,12)[0]
            used=struct.unpack_from('<I',h,40)[0]
            h[52:56]=bytes(4)
            encrypted=f.read(((size+511)//512+(used+511)//512)*512)
            state=cipher.decrypt(bytes(h[72:84]),encrypted+h[496:],bytes(h[:496]))
            assert NOTE.encode() in state and b'Proof.bin' in state
            assert OLD.encode() not in state and REPLACEMENT.encode() not in state
            assert NOTE.encode() not in encrypted
        f.seek(262144*512)
        blocks=0
        for _ in range(130):
            body=f.read(65536)
            trailer=f.read(512)
            assert src.sample not in body
            if trailer[:8]!=b'PRVOBJ01':break
            blocks+=1
        per_file=(len(src.proof)+65535)//65536
        assert blocks==2*per_file
        f.seek((262144+per_file*129)*512)
        for n in range(per_file):
            body=f.read(65536)
            tr=f.read(512)
            assert tr[:8]==b'PRVOBJ01' and struct.unpack_from('<I',tr,40)[0]==n
            block=cipher.decrypt(tr[480:492],body+tr[492:508],tr[:480])
            assert block==src.proof[n*65536:(n+1)*65536].ljust(65536,b'\0')
    print('PASS both generations and all new large-file records independently verified',flush=True)

def unlock(v,secret):
    mark=len(v.read())
    v.text(secret);v.key('ret',.3);v.wait('Session: unlocked',90,mark)
    assert secret not in v.read()

def test():
    src.stick=WORK/'security-input.fat'
    extra=src.prepare();immutable=digest(src.stick)
    shutil.copyfile(CLEAN,DISK)
    with Desk('security',chipset='q35',source=None,mem=256,disk=DISK,extra=extra) as v:
        v.ready();unlock(v,OLD)
        v.key('meta_l-n',.52);v.key('ctrl-n',.52);v.text(NOTE)
        v.key('ctrl-s',.5);v.key('alt-f4',.39)
        v.launch('aktar');v.wait('Exchange: FAT16 source=0 entries=1')
        v.key('ret',.3);v.wait('Exchange: imported type=8 bytes='+str(len(src.proof)),35)
        v.key('alt-f4',.55)
        v.key('meta_l-i',.5);v.key('3',.44);v.shot('entry')
        v.key('f5',.4);v.wait('Security: idle_ms=0')
        v.clean_shot('options')
        before=digest(DISK)
        v.key('ret',.4);v.text('wrong pass');v.key('tab')
        v.text(REPLACEMENT);v.key('tab');v.text('mismatch')
        v.key('ret',.4);v.shot('mismatch');v.text(REPLACEMENT)
        v.key('ret',.38);v.wait('Security: password change denied',120)
        v.shot('wrong',.55)
        assert digest(DISK)==before
        v.text(OLD);v.key('tab');v.text(REPLACEMENT);v.key('tab');v.text(REPLACEMENT)
        v.clean_shot('new')
        v.key('ret',.4)
        v.wait('Password: staging records=',180)
        v.wait('Password: finish phase=3',90)
        assert OLD not in v.read() and REPLACEMENT not in v.read()
        v.clean_shot('done')
        v.key('ret',.5);v.key('2',.52);v.wait('Security: delay=60000',7)
        v.clean_shot('delay')
        v.key('esc',.44)
        v.key('meta_l-shift-s',.52);v.shot('select')
        print("Password updated; testing idle timer",flush=True)
        v.wait('Session: auto-lock idle_ms=',125)
        v.wait('screen locked, encrypted=1',7)
        v.clean_shot('idle')
        elapsed=int(v.read().split('Session: auto-lock idle_ms=')[-1].splitlines()[0])
        assert 60000<=elapsed<63000,elapsed
        print("Auto-locked after",elapsed,'ms',flush=True)
        v.text(OLD);v.key('ret',.5)
        v.wait('Session: authentication failed',120)
        v.shot('rejected',1.6)
        unlock(v,REPLACEMENT)
        v.clean_shot('resumed')
        assert 'PANIC' not in v.read()
    assert immutable==digest(src.stick)
    confirm_disk()
    with Desk('security-boot',chipset='q35',source=None,efi=True,disk=DISK,mem=256) as v:
        v.ready();unlock(v,REPLACEMENT)
        v.launch('proof');v.wait('Inspect: id=',6)
        v.key('f5',.4)
        v.wait('Inspect: SHA256 '+hashlib.sha256(src.proof).hexdigest(),60)
        v.shot('disk',.5);v.key('esc',.4)
        v.key('meta_l-i',.5);v.key('3',.4);v.key('f5',.5)
        v.wait('Security: idle_ms=60000',8)
    print('PASS password, encrypted file, inactivity lock, cold EFI, per-profile setting',flush=True)

if __name__=='__main__':
    if '--reuse' not in sys.argv:
        src.path=CLEAN;src.extended=True
        src.setup();src.verify(2)
    test()
