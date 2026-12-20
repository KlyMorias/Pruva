"""PDF import, viewing and creation entirely within the installed OS.
The independent verifier reads only the copies exported by the guest.
"""
import shutil,subprocess,sys
import fitz,numpy as np
from PIL import Image
from install import run
from machine import WORK,ROOT
from interact import Desk
from exchange import SHARE,digest
from sheet import CSV
from book import fixtures

def setup(folder):
    folder.mkdir(exist_ok=True,parents=True)
    if not (WORK/'pdf/note.pdf').is_file():
        subprocess.run(['make','check-publish'],cwd=ROOT,check=True)
    pdf=fixtures()
    (folder/'Gezi.csv').write_bytes(CSV.encode())
    shutil.copyfile(ROOT/'media/Ufuk.png',folder/'Yelken.png')
    for file,name in [('compressed','Gecit'),('private','Kilitli'),('truncated','Eksik'),('other','Tasarim')]:
        shutil.copyfile(pdf/(file+'.pdf'),folder/(name+'.pdf'))
    files=['Gezi.csv','Yelken.png','Gecit.pdf','Kilitli.pdf','Eksik.pdf','Tasarim.pdf']
    card=folder/'card.img'
    with card.open('wb') as f:f.truncate(32<<20)
    subprocess.run(['mkfs.fat','-F','16','-n','SAYFA',card],check=True)
    for item in files:subprocess.run(['mcopy','-i',card,folder/item,'::/'],check=True)
    return card,files

def create(v,step,which):
    mark=len(v.read());v.key('ctrl-p',.5)
    v.wait('Print: PDF id=',25,mark)
    v.wait('Paper: page=1 ',24,mark)
    v.clean_shot(which)
    v.key('ctrl-e',.65);v.wait('Window open: Aktarım',12,mark)
    v.key('ret',.4);v.key('ret',.68)
    v.wait(f'Exchange: exported PRV{step:05d}.PDF',25,mark)
    v.key('alt-f4',.27);v.key('alt-f4',.26);v.key('alt-f4',.35)

def verify(disk,folder):
    for step in range(1,4):
        data=subprocess.check_output(['mtype','-i',f'{disk}@@{SHARE}',f'::/PRV{step:05d}.PDF'])
        path=folder/f'copy-{step}.pdf'
        path.write_bytes(data)
        with fitz.open(path) as doc:
            assert not doc.is_repaired and len(doc)==1
            extra=subprocess.check_output(['pdftotext','-layout',path,'-'],text=True)
            if step==1:
                for x in (extra,doc[0].get_text()):
                    assert 'Şile ve İzmir' in x and 'Göl kıyısı' in x and 'Işık ve İpek' in x,x[:160]
            if step==2:
                for x in (extra,doc[0].get_text()):
                    assert all(v in x for v in ('Konaklama','4950','Rehber','491')),x[:320]
            if step==3:
                pixels=fitz.Pixmap(doc,doc[0].get_images()[0][0])
                image=np.frombuffer(pixels.samples,np.uint8).reshape(pixels.height,pixels.width,3)
                expected=np.asarray(Image.open(ROOT/'media/Ufuk.png').convert('RGB'))
                assert np.array_equal(image,expected),np.mean(np.abs(image.astype(np.int16)-expected))
            print(step,len(data),'bytes',doc.metadata['title'],'verified',flush=True)

def test(reuse):
    if not reuse:run('sata',256,'paper')
    area=WORK/'paper-output';card,files=setup(area)
    disk=area/'system.raw'
    shutil.copyfile(WORK/'paper-install.raw',disk)
    start=digest(card)
    opts=['-drive',f'file={card},format=raw,if=none,readonly=on,id=flash','-device','usb-storage,drive=flash,bus=xhci.0']
    with Desk('documents',chipset='q35',source=None,disk=disk,extra=opts) as v:
        v.ready();v.launch('aktar')
        v.wait('Exchange: FAT16 source=0 entries=6',8)
        for i,item in enumerate(files):
            if i:v.key('down',.28)
            mark=len(v.read());v.key('ret',.36)
            kind=9 if not i else 3 if i==1 else 12
            v.wait(f'Exchange: imported type={kind} bytes=',20,mark)
            v.wait('PruvaFS: saved generation=',12,mark)
        v.key('alt-f4',.38)
        v.launch('gecit');v.wait('Paper: pages=4 CPL=3',14)
        v.wait('Paper: page=1 ',16)
        v.key('ctrl-f',.33);v.text('şişli\n');v.wait('Paper: matches=41 active=1',7)
        v.clean_shot('text')
        v.key('esc',.38);v.key('end',.42);v.wait('Paper: page=4 ',14)
        v.key('alt-f4',.34)
        for name,code in [('kilitli',-2),('eksik',-1)]:
            v.launch(name);v.wait('Paper: error='+str(code),10);v.clean_shot(name)
            v.key('alt-f4',.3)
        mark=len(v.read());v.launch('tasarim')
        v.wait('Paper: page=1 ',18,mark);v.clean_shot('drawing')
        v.key('alt-f4',.32)
        v.key('meta_l-n',.47);v.key('ctrl-n',.35)
        v.text('Şile ve İzmir\nGöl kıyısı\nIşık ve İpek',.14)
        create(v,1,'memo')
        v.launch('gezi.csv');v.wait('Table: opened id=9',10)
        create(v,2,'cells')
        v.launch('yelken');v.wait('Gallery: PNG 448x252',12)
        create(v,3,'still')
        print('\n'.join(x for x in v.read().splitlines() if x.startswith(('Print:','Paper:'))),flush=True)
        assert 'PANIC' not in v.read() and 'Task stopped' not in v.read()
    assert digest(card)==start
    verify(disk,area)
    with Desk('documents-boot',chipset='q35',efi=True,source=None,disk=disk,mem=256) as v:
        v.ready();v.launch('sayfa');v.clean_shot('library')
        v.key('end',.26);v.key('ret',.54);v.wait('Paper: page=1 ',20)
        v.clean_shot('reopened')
        assert 'Paper: error=' not in v.read()
    print('PASS USB import, document isolation, navigation, Turkish search, 3 PDF exports, cold EFI boot')
if __name__=='__main__':test('--reuse' in sys.argv)
