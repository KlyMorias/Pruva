"""Read an XLSX from read-only USB, choose each visible worksheet, edit,
save, export and verify the guest files independently after a cold boot."""
from io import BytesIO
import shutil
import subprocess
import sys
from zipfile import ZipFile
from xml.etree import ElementTree as ET

import openpyxl
from exchange import SHARE,digest
from interact import Desk
from install import run
from machine import WORK
from office import fixtures
from picker import open_local,from_path,save


def export(v,short):
    p=len(v.read())
    v.key('ctrl-e',.48)
    v.wait('Window open: Aktarım',8,p)
    v.key('ret',.43);v.key('ret',.63)
    v.wait('Exchange: exported PRV'+short,18,p)
    v.key('alt-f4',.5)


def device(name,src,filename):
    card=WORK/(name+'.img')
    with card.open('wb') as f:f.truncate(32<<20)
    subprocess.run(['mkfs.fat','-F','16','-n','PUSET',card],check=True)
    subprocess.run(['mcopy','-i',card,src,'::/'+filename],check=True)
    return card,['-drive',f'file={card},format=raw,if=none,readonly=on,id=doc',
                 '-device','usb-storage,drive=doc,bus=xhci.0']


def read(disk,filename):
    return BytesIO(subprocess.check_output(['mtype','-i',f'{disk}@@{SHARE}','::/'+filename]))


def main():
    if '--reuse' not in sys.argv:run('sata',256,'calcbook')
    disk=WORK/'book-edit.raw'
    shutil.copyfile(WORK/'calcbook-install.raw',disk)
    fixtures()
    card,opts=device('spreadsheet',WORK/'office/source.xlsx','Sefer.xlsx')
    original=digest(card)
    with Desk('spreadsheet',chipset='q35',source=None,disk=disk,extra=opts,mem=256) as v:
        v.ready();v.launch('aktar')
        v.wait('Exchange: FAT16 source=0 entries=1',8)
        v.key('ret',.58);v.wait('Exchange: imported type=14',7)
        v.click(901,661)
        v.wait('Office: imported id=9 sheets=2 flags=32 CPL=3',15)
        v.clean_shot('chooser')
        v.key('down',.33);v.key('ret',.42)
        v.wait('Table: opened id=-1 rows=1 cols=2',15)
        v.clean_shot('izmir')
        save(v,'İzmir.ods',9)
        v.wait('Table: workbook id=10 format=4',8)
        export(v,'00001.ODS')
        open_local(v,9);pos=len(v.read())
        from_path(v,'/Belgeler/Sefer.xlsx','Tablolar')
        v.wait('Office: imported id=9 sheets=2',15,pos)
        v.key('ret',.5);v.wait('Table: opened id=-1 rows=4 cols=3',8)
        v.clean_shot('istanbul')
        save(v,'Yolculuk.xlsx',9)
        v.wait('Table: workbook id=11 format=3',8)
        v.key('ctrl-home',.25);v.key('right',.25);v.key('down',.25)
        v.text('34',.15);v.key('ret',.33);v.key('ctrl-s',.5)
        v.clean_shot('recalculated')
        export(v,'00001.XLS')
        v.key('alt-f4',.4)
        assert 'PANIC' not in v.read()
    assert digest(card)==original
    with ZipFile(read(disk,'İzmir.ods')) as z:
        strings=''.join(ET.fromstring(z.read('content.xml')).itertext())
        assert 'İlk' in strings and 'Örnek' in strings
    for cached in (False,True):
        b=openpyxl.load_workbook(read(disk,'Yolculuk.xlsx'),data_only=cached)
        s=b.active
        assert s['B2'].value==34 and s['A2'].value=='Yıldız'
        assert s['B4'].value==(76 if cached else '=SUM(B2:B3)')
        assert s['C4'].value==(84 if cached else '=B3*2')
        b.close()
    with Desk('spreadsheet-cold',chipset='q35',source=None,efi=True,disk=disk,mem=256) as v:
        v.ready();v.launch('tablo')
        for title,line in [('Yolculuk.xlsx','Table: opened id=11 rows=4 cols=3'),
                           ('İzmir.ods','Table: opened id=10 rows=1 cols=2'),
                           ('Sefer.xlsx','Office: imported id=9 sheets=2')]:
            mark=len(v.read())
            open_local(v,9);from_path(v,'/Belgeler/'+title,'Tablolar')
            v.wait(line,15,mark)
        v.key('esc',.4);v.clean_shot('original')
    print('PASS XLSX/ODS transfer, CPL3 multi-sheet selection, edits, recomputation, exports, cold EFI')

if __name__=='__main__':main()
