"""Opt-in encrypted installation. The password here is a disposable test
fixture, never a default account or a secret embedded in the system."""
from interact import Desk
from machine import WORK
from safety import digest
import hashlib,re,time,struct,sys,subprocess
from cryptography.hazmat.primitives.ciphers.aead import ChaCha20Poly1305

secret='beyaz yelken 12'
extended='--store' in sys.argv
path=WORK/('locked-store-test.raw' if extended else 'locked-test.raw')
block=65536
sample=b'PruvaStore record test: '+bytes(range(255))
proof=(sample*(31*block//len(sample)+1))[:31*block+11]
stick=WORK/'vault-input.fat'
def prepare():
    file=WORK/'Proof.bin'
    file.write_bytes(proof)
    with stick.open('wb') as f:f.truncate(16<<20)
    subprocess.run(['mkfs.fat','-F','16','-n','ORNEK',stick],check=True)
    subprocess.run(['mcopy','-i',stick,file,'::/'],check=True)
    return ['-drive',f'file={stick},format=raw,id=data,if=none,readonly=on','-device','usb-storage,drive=data,bus=xhci.0']
def options(): return dict(chipset='q35',disk=path)
def setup():
    if path.is_symlink():raise RuntimeError('unsafe test path')
    with path.open('wb') as f:f.truncate((192 if extended else 128)<<20)
    with Desk('privacy-install',**options()) as v:
        v.ready();v.key('f2',.45)
        v.key('down',.35);v.key('ret',.4)
        v.text('Ada')
        v.shot('person',.5)
        v.key('f5',.4)
        v.text(secret,.09);v.key('tab')
        v.text('wrong',.1);v.key('ret',.5)
        v.shot('mismatch')
        v.text(secret,.095)
        v.shot('password',.4)
        begin=time.monotonic()
        v.key('ret',.5);v.shot('deriving')
        v.wait('SETUP encryption selected=1',100)
        print('KDF in emulator',round(time.monotonic()-begin,2),'s',flush=True)
        v.shot('chosen',.45);v.key('ret',.45)
        v.wait('SETUP step=2')
        v.key('spc',.5);v.shot('confirm');v.key('ret',.45)
        v.wait('INSTALL complete',85)
        v.key('ret',.5);v.proc.wait(10)
        assert secret not in v.read()
def verify(expected,must_contain=None):
    # Use a different implementation of both primitives to decrypt each bank.
    newest=None
    with path.open('rb') as f:
        salt=None
        nonces=[]
        for i in range(2):
            f.seek((133120+32768*i)*512)
            h=bytearray(f.read(512))
            magic,version,rootlen,gen=struct.unpack_from('<8sIIQ',h)
            assert magic==b'PRUVAFS2' and version==2
            rounds,=struct.unpack_from('<I',h,84)
            assert rounds==600000
            assert h[89]==1
            if not salt:
                salt=h[56:72]
                key=hashlib.pbkdf2_hmac('sha256',secret.encode(),salt,rounds)
            assert h[56:72]==salt
            iv=bytes(h[72:84]);assert iv not in nonces
            nonces.append(iv)
            used,=struct.unpack_from('<I',h,40)
            data=f.read(((rootlen+511)//512+(used+511)//512)*512)
            assert secret.encode() not in data and 'İlk notum'.encode() not in data
            if must_contain:assert must_contain not in data
            h[52:56]=bytes(4)
            plain=ChaCha20Poly1305(key).decrypt(iv,data+h[496:],bytes(h[:496]))
            assert plain[:4]==b'Ada\0'
            if not newest or newest[0]<gen:newest=gen,plain
        if extended and must_contain:
            f.seek(262144*512)
            uid=h[24:40]
            cipher=ChaCha20Poly1305(key)
            for index,off in enumerate(range(0,len(proof),block)):
                data=f.read(block)
                tr=f.read(512)
                assert tr[:8]==b'PRVOBJ01' and tr[8:24]==uid
                if index==0:identity=tr[24:40]
                assert tr[24:40]==identity
                count=min(block,len(proof)-off)
                assert struct.unpack_from('<IIII',tr,40)==(index,len(proof),count,1)
                iv=tr[480:492]
                assert iv not in nonces and sample not in data
                nonces.append(iv)
                chunk=cipher.decrypt(iv,data+tr[492:508],tr[:480])
                assert chunk==proof[off:off+count].ljust(block,b'\x00')
            print('PruvaStore encrypted data, padding and metadata verified',index+1,'records',flush=True)
    assert newest[0]==expected
    if must_contain:assert must_contain in newest[1]
    print('Independent decryption of both snapshots PASS, newest',newest[0],flush=True)

def session():
    start=digest(path)
    extra=prepare() if extended else []
    if extended:original=digest(stick)
    with Desk('privacy-login',source=None,extra=extra,**options()) as v:
        v.ready()
        assert 'PruvaFS: locked' in v.read()
        v.shot('login')
        v.key('meta_l-e',.4)
        assert 'Window open:' not in v.read() and 'DESKTOP' not in v.read()
        v.text('yanlis parola',.095);v.key('ret',.5)
        v.wait('authentication failed',95)
        v.shot('denied',1.6)
        assert digest(path)==start and 'DESKTOP' not in v.read()
        v.text(secret,.095);v.key('ret',.5)
        v.wait('Session: unlocked',95)
        assert 'DESKTOP installed' in v.read()
        v.clean_shot('desktop')
        v.key('meta_l-n',.6);v.key('ctrl-n',.55)
        v.text('sahil notu 42',.125);v.key('ctrl-s',.5)
        v.wait('PruvaFS: saved',9)
        if extended:
            v.launch('aktar')
            v.wait('Exchange: FAT16 source=0 entries=1',8)
            mark=len(v.read())
            v.key('ret',.4)
            v.wait('Exchange: imported type=8 bytes='+str(len(proof)),25)
            v.wait('PruvaFS: saved generation=',15,mark)
            v.key('alt-f4',.5)
        v.key('meta_l-l',.5)
        v.wait('screen locked, encrypted=1',5)
        v.clean_shot('locked')
        marker=len(v.read())
        v.text(secret,.12);v.key('ret',.5)
        v.wait('Session: unlocked',100,marker)
        v.clean_shot('unlocked')
        assert secret not in v.read()
        print(v.read()[-660:],flush=True)
        generations=re.findall(r'PruvaFS: saved generation=(\d+) used=',v.read())
    verify(int(generations[-1]),b'sahil notu 42')
    if extended:
        assert digest(stick)==original
        with Desk('privacy-cold',source=None,**options()) as v:
            v.ready()
            v.text(secret,.12);v.key('ret',.5)
            v.wait('Session: unlocked',100)
            v.launch('proof')
            v.wait('Inspect: id=',5)
            v.key('f5')
            v.wait('Inspect: SHA256 '+hashlib.sha256(proof).hexdigest(),40)
            v.clean_shot('hash')
            print('PASS encrypted cold boot, large-file read and digest',flush=True)
if __name__=='__main__':
    if '--resume' not in sys.argv:setup()
    verify(2)
    session()
