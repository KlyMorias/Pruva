"""Exercise read-only USB drives and the installed append-only FAT share."""
from interact import Desk
from machine import WORK, OUT
from install import run
import hashlib, shutil, subprocess, sys

SHARE=198656*512
MESSAGE='İstanbul Boğazı\nKüçük bir yelkenli\nIşık, özgürlük ve gökyüzü\n'
def digest(p):
    with p.open('rb') as f:return hashlib.file_digest(f,'sha256').digest()
def stick(bits):
    root=WORK/'exchange'
    root.mkdir(exist_ok=True,parents=True)
    path=root/f'card{bits}.img'
    if bits==0:
        shutil.copyfile(OUT/'Pruva.img',path)
        target=f'{path}@@{SHARE}'
    else:
        with path.open('wb') as f:f.truncate((32 if bits==16 else 64)<<20)
        subprocess.run(['mkfs.fat','-F',str(bits),'-n','KIYI',path],check=True)
        target=str(path)
    doc=root/'Yolculuk notları.txt'
    doc.write_bytes(b'\xef\xbb\xbf'+MESSAGE.replace('\n','\r\n').encode())
    subprocess.run(['mmd','-i',target,'::/Belgeler'],check=True)
    subprocess.run(['mcopy','-i',target,doc,'::/Belgeler/'],check=True)
    return path

def run_test(bits,installed):
    path=stick(bits)
    before=digest(path)
    opts={'chipset':'q35','extra':['-drive',f'file={path},if=none,id=removable,format=raw,readonly=on','-device','usb-storage,id=flash,drive=removable,bus=xhci.0']}
    if installed:
        raw=WORK/'exchange'/'installed.raw'
        shutil.copyfile(WORK/'sata-install.raw',raw)
        opts.update(source=None,disk=raw)
    with Desk(f'exchange-{bits}',**opts) as v:
        v.ready()
        v.wait('USB storage slot=',2)
        if not installed:
            v.key('ret',.5)
            v.wait('DESKTOP live',6)
        v.launch('aktar')
        v.wait('Window open: Aktarım',6)
        v.shot('root')
        v.wait(f'Exchange: FAT{bits or 16} source=0 entries=1 depth=0',4)
        v.key('ret',.5)
        v.wait('entries=1 depth=1',4)
        v.shot('files')
        v.key('ret',.6)
        v.wait(f'Exchange: imported type=2 bytes={len(MESSAGE.encode())}',4)
        v.clean_shot('copied')
        if installed:
            v.key('2',.4)
            v.key('end',.3)
            v.shot('outgoing')
            v.key('ret',.45)
            v.shot('accept')
            v.key('esc',.2)
            assert 'Exchange: exported' not in v.read()
            v.key('ret',.3)
            v.key('ret',.6)
            v.wait('Exchange: exported PRV00001.TXT',6)
            v.clean_shot('exported')
        else:
            v.call('device_del',id='flash')
            v.wait('USB released',6)
            v.shot('removed',.6)
            assert 'PANIC' not in v.read()
        print(v.read()[-650:],flush=True)
    assert before==digest(path)
    if installed:
        out=subprocess.check_output(['mtype','-i',f'{raw}@@{SHARE}','::/PRV00001.TXT'])
        assert out==MESSAGE.encode(),repr(out)
        partition=raw.with_suffix('.fat')
        with raw.open('rb') as f:
            f.seek(SHARE)
            partition.write_bytes(f.read(57344*512))
        subprocess.run(['fsck.fat','-nv',partition],check=True,stdout=subprocess.DEVNULL)
    print('PASS USB read-only FAT',bits or 'GPT + 16', 'and verified export' if installed else 'and hot detach',flush=True)

if __name__=='__main__':
    if '--reuse' not in sys.argv: run('sata')
    for b in [16,32,0]:run_test(b,b==32)
