"""Native open/save dialogs with nested folders, search, keyboard, mouse
and cold-boot verification. All devices are disposable QEMU files."""
import shutil,sys,subprocess
from interact import Desk
from machine import WORK
from install import run
from exchange import SHARE
from PIL import Image
from io import BytesIO

TEXT='Gecenin rengi\nDeniz ve kıyı'
PATH='/Masaüstü/Yelken/Gece.txt'
TARGET=WORK/'picker-main.raw'

def open_local(v,kind):
    pos=len(v.read())
    v.key('ctrl-o',.48)
    v.wait('Picker: open type='+str(kind),6,pos)

def from_path(v,path,app):
    pos=len(v.read())
    v.key('ctrl-l',.38);v.text(path,.16);v.key('ret',.47)
    v.wait('Window open: '+app,9,pos)

def save(v,title,expect,shift=True):
    pos=len(v.read())
    v.key('ctrl-shift-s' if shift else 'ctrl-s',.55)
    v.wait('Picker: save type='+str(expect),6,pos)
    v.text(title)
    v.key('ret',.56)
    v.wait('Picker: saved parent=',8,pos)

def documents():
    with Desk('picker-notes',source=None,chipset='q35',disk=TARGET,mem=256) as v:
        v.ready();v.key('meta_l-n',.5);v.key('ctrl-n',.47)
        v.wait('Window open: Notlar arg=9')
        v.text(TEXT);v.key('ctrl-shift-s',.56)
        v.wait('Picker: save type=2',7)
        v.clean_shot('save')
        v.text('Yeni not.txt');v.key('ret',.46)
        v.shot('conflict')
        assert 'Notes: saved copy' not in v.read()
        v.key('ctrl-5',.39);v.wait('Picker: directory=4',5)
        v.key('ctrl-shift-n',.36);v.text('Yelken')
        v.clean_shot('folder')
        v.key('ret',.4);v.wait('Picker: directory=10',5)
        v.text('Gece.txt');v.clean_shot('target');v.key('ret',.52)
        v.wait('Notes: saved copy id=11',8)
        v.key('ctrl-a',.27);v.text('Lacivert');v.key('ctrl-s',.54)
        open_local(v,2)
        v.key('ctrl-l',.35);v.text('/Yok');v.key('ret',.4)
        v.shot('missing');v.key('esc',.33)
        v.key('alt-up',.37);v.key('alt-left',.4)
        v.key('ctrl-6',.4);v.clean_shot('recent')
        v.key('ctrl-f',.35);v.text('yeni not')
        v.clean_shot('search')
        pos=len(v.read());v.key('ret',.52)
        v.wait('Window open: Notlar arg=9',6,pos)
        v.shot('original');v.key('alt-f4',.38)
        v.launch('çizim')
        v.wait('Window open: Çizim',6)
        v.drag(575,380,765,490)
        save(v,'Kroki',3)
        open_local(v,3);v.clean_shot('drawing')
        from_path(v,'/Resimler/Kroki.bmp','Çizim')
        v.key('alt-f4',.4);v.launch('müzik')
        v.wait('Window open: Müzik',6)
        save(v,'Ritim',5,False)
        open_local(v,5);from_path(v,'/Müzik/Ritim.mid','Müzik')
        v.key('alt-f4',.43);v.launch('tablo')
        v.wait('Window open: Tablolar',8)
        v.text('İskele');v.key('ret',.3)
        save(v,'Sahil.tsv',9)
        open_local(v,9);from_path(v,'/Belgeler/Sahil.tsv','Tablolar')
        assert 'PANIC' not in v.read()
        print(v.read()[-800:],flush=True)
def cold():
    with Desk('picker-boot',source=None,chipset='q35',disk=TARGET,efi=True,mem=256) as v:
        v.ready();v.key('meta_l-n',.5);open_local(v,2)
        # Mouse path to the desktop directory using the real modal.
        v.click(407,495)
        v.wait('Picker: directory=4 entries=1',6)
        v.key('ret',.38)
        v.wait('Picker: directory=10 entries=1',6)
        v.key('ret',.53)
        v.wait('Window open: Notlar arg=11',6)
        v.shot('copy')
        open_local(v,2);from_path(v,'/Belgeler/Yeni not.txt','Notlar arg=9')
        v.shot('original')
        v.key('alt-f4',.4);v.launch('galeri');open_local(v,3)
        from_path(v,'/Resimler/Kroki.bmp','Galeri')
        v.clean_shot('art')
        v.key('alt-f4',.4)
        v.launch('aktar');v.key('2',.3)
        v.key('home',.26)
        for ext in ['00001.TXT','00002.TXT','00001.BMP','00001.MID','00001.TSV']:
            v.key('down',.27);v.key('ret',.36);v.key('ret',.45)
            v.wait('Exchange: exported PRV'+ext,25)
        assert 'PANIC' not in v.read()
    def read(alias):
        return subprocess.check_output(['mtype','-i',f'{TARGET}@@{SHARE}','::/PRV'+alias])
    assert read('00001.TXT').decode()==TEXT
    assert read('00002.TXT').decode()=='Lacivert'
    painting=Image.open(BytesIO(read('00001.BMP')))
    assert painting.size==(640,360) and len(painting.getcolors())>1
    assert read('00001.MID').startswith(b'MThd')
    assert 'İskele' in read('00001.TSV').decode()
    print('PASS native file dialogs, location, recent, search, conflict, keyboard/mouse, two notes, art, sheet and MIDI')

if __name__=='__main__':
    if '--cold' not in sys.argv:
        if '--reuse' not in sys.argv:run('sata',256,'picker')
        shutil.copyfile(WORK/'picker-install.raw',TARGET)
        documents()
    cold()
