"""Real disk round trip through xHCI, ZIP, Files and the FAT16 share."""
from machine import WORK
from install import run
from exchange import digest,SHARE
from interact import Desk
from zipfile import ZipFile,ZIP_DEFLATED,ZIP_STORED
import random,io,sys,shutil,subprocess

def test(reuse):
    if not reuse:run('sata',192,'archive')
    disk=WORK/'archive-session.raw';shutil.copyfile(WORK/'archive-install.raw',disk)
    source=WORK/'Kutu.zip'
    records={'Örnek/':b'','Örnek/Not.txt':'Doğu Marmara · ıİş\n'.encode(),
             'Örnek/Şehir.csv':"İl;Bölge\nİzmir;Ege\n".encode(),
             'Örnek/Boş klasör/':b'', 'Örnek/İç/':b'', 'Örnek/İç/Kayıt.bin':random.Random(80).randbytes(100813),
             'Örnek/İç/başlangıç.log':b'abc'*3443, 'Sayfa.txt':b'Welcome to the archive.\r\n'}
    with ZipFile(source,'w',ZIP_DEFLATED) as z:
        for name,data in records.items():z.writestr(name,data,ZIP_STORED if name.endswith('.bin') else ZIP_DEFLATED)
    card=WORK/'archive-source.img'
    with card.open('wb') as f:f.truncate(32<<20)
    subprocess.run(['mkfs.fat','-F','16','-n','BAGAJ',card],check=True)
    subprocess.run(['mcopy','-i',card,source,'::/'],check=True)
    before=digest(card)
    args=['-drive',f'file={card},format=raw,if=none,readonly=on,id=bag','-device','usb-storage,drive=bag,bus=xhci.0']
    with Desk('zip-reader',source=None,disk=disk,chipset='q35',extra=args) as v:
        v.ready()
        v.launch('aktar')
        v.wait('source=0 entries=1',10)
        v.key('ret',.6);v.wait('Exchange: imported type=10',15)
        v.click(901,661)
        v.wait('ZIP: opened id=9 entries=8 ok=1',10)
        v.clean_shot('contents')
        v.key('f5',.65);v.wait('ZIP: verified id=9',10)
        v.key('ctrl-ret',.85);v.wait('ZIP: extracted id=9 member=-1',15)
        v.clean_shot('unpacked')
        v.key('ctrl-a',.4);v.key('ctrl-shift-z',.82)
        v.wait('ZIP: created id=',20)
        v.wait('entries=8 ok=1',10,v.read().index('ZIP: created'))
        v.shot('stored',.55)
        v.key('end',.25);v.key('ret',.9)
        v.wait('member=7 target=',15)
        v.key('alt-f4',.5)
        v.key('ctrl-e',.65)
        v.key('ret',.46);v.key('ret',.46)
        v.wait('Exchange: exported PRV00001.ZIP',12)
        v.key('alt-f4',.48);v.key('alt-f4',.45)
        v.key('alt-f4',.5);v.key('ret',.4)
        v.proc.wait(15)
        print(v.read()[-1050:])
    assert digest(card)==before
    result=subprocess.check_output(['mtype','-i',f'{disk}@@{SHARE}','::/PRV00001.ZIP'])
    with ZipFile(io.BytesIO(result)) as z:
        assert z.testzip() is None
        assert {i.filename:z.read(i) for i in z.infolist()}==records
        assert any(i.compress_type==8 for i in z.infolist()) and any(i.compress_type==0 for i in z.infolist())
    with Desk('zip-reboot',source=None,disk=disk,chipset='q35') as v:
        v.ready()
        v.launch('arşiv')
        v.wait('Window open: Arşiv',7)
        v.key('end',.24);v.key('ret',.7)
        v.wait('entries=8 ok=1',9)
        v.key('f5',.64);v.wait('ZIP: verified',10)
        v.clean_shot('zip-after-power')
        print(v.read()[-460:])
    print('PASS ZIP import, list, verify, all, one, recursive pack, Unicode, empty directory, cross-extent export, cold boot')
if __name__=='__main__':test('--reuse' in sys.argv)
