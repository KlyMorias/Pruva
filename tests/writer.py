"""External DOCX, styled editing, find/replace and pagination on a real
installed guest. Verify exports with independent DOCX and PDF readers."""
import shutil
import sys
from xml.etree import ElementTree as ET
from zipfile import ZipFile

import docx
import fitz

from exchange import digest
from install import run
from interact import Desk
from machine import WORK
from office import fixtures
from picker import save,open_local,from_path
from workbook import device,export,read


def imported(disk):
    fixtures()
    card,opts=device('word-source',WORK/'office/source.docx','Kaynak.docx')
    original=digest(card)
    with Desk('word-import',chipset='q35',source=None,disk=disk,extra=opts,mem=256) as v:
        v.ready();v.launch('aktar')
        v.wait('Exchange: FAT16 source=0 entries=1',9)
        v.key('ret',.6);v.wait('Exchange: imported type=13',8)
        v.click(901,661)
        v.wait('Office: imported id=9 sheets=0 flags=2 CPL=3',15)
        v.wait('Writer: opened id=9 attached=0',12)
        v.clean_shot('source')
        v.key('ctrl-end',.31);v.key('ret',.35)
        v.text('Kayıt',.145)
        save(v,'Kopya.odt',13)
        v.clean_shot('copy')
        export(v,'00001.ODT')
    assert digest(card)==original
    with ZipFile(read(disk,'Kopya.odt')) as z:
        text=''.join(ET.fromstring(z.read('content.xml')).itertext())
        assert 'Kayıt' in text and 'kalın' in text and 'Çalışma' in text
    print('PASS isolated external DOCX, detached draft and ODT',flush=True)


def author(disk):
    with Desk('word-write',chipset='q35',source=None,disk=disk,mem=256) as v:
        v.ready();v.launch('yazı')
        v.wait('Window open: Yazı',6)
        v.clean_shot('blank')
        v.key('ctrl-1',.35);v.text('İzmir Körfezi\n',.147)
        v.key('ctrl-b',.34);v.text('Güneş',.145);v.key('ctrl-b',.3)
        v.text(' doğdu. İlk vapur yolda.\n',.14)
        v.key('ctrl-shift-8',.32)
        v.text('Konak İskelesi\nBostanlı İskelesi\n',.135)
        v.key('ret',.33);v.text('Dönüş vakti',.16)
        v.key('ctrl-h',.45);v.text('vakti',.16);v.key('tab',.34);v.text('saati',.16)
        v.clean_shot('replace');v.key('ret',.44);v.key('esc',.35)
        v.key('ctrl-z',.27);v.key('ctrl-y',.37);v.key('ctrl-end',.4)
        v.clean_shot('page')
        v.key('ctrl-ret',.44);v.key('ctrl-2',.35);v.text('İkinci sayfa\n',.14)
        v.key('ctrl-i',.27);v.text('Kıyıda ışık',.15);v.key('ctrl-i',.26)
        v.key('ctrl-home',.45)
        save(v,'Seyir.docx',13)
        v.key('ctrl-home',.4);v.clean_shot('saved')
        export(v,'00001.DOC')
        v.key('ctrl-p',.68)
        v.wait('Paper: pages=2 CPL=3',20)
        v.wait('Paper: page=1',24)
        v.clean_shot('published')
        export(v,'00001.PDF')
        assert 'PANIC' not in v.read()
    data=read(disk,'Seyir.docx')
    (WORK/'word-write'/'Seyir.docx').write_bytes(data.getvalue())
    doc=docx.Document(data)
    page=[p.text for p in doc.paragraphs]
    print(page,flush=True)
    assert page==['İzmir Körfezi','Güneş doğdu. İlk vapur yolda.','Konak İskelesi','Bostanlı İskelesi',
                  'Dönüş saati','İkinci sayfa','Kıyıda ışık']
    assert doc.paragraphs[0].style.style_id=='Title'
    assert doc.paragraphs[1].runs[0].bold and doc.paragraphs[1].runs[0].text=='Güneş'
    assert doc.paragraphs[-1].runs[0].italic
    assert doc.paragraphs[-2].paragraph_format.page_break_before
    pdf=read(disk,'PRV00001.PDF')
    (WORK/'word-write'/'Seyir.pdf').write_bytes(pdf.getvalue())
    with fitz.open(stream=pdf.getvalue(),filetype='pdf') as doc:
        assert len(doc)==2 and not doc.is_repaired
        assert 'Dönüş saati' in doc[0].get_text() and 'Kıyıda ışık' in doc[1].get_text()
    print('PASS styled Turkish DOCX, find, replace, undo/redo, two-page PDF with live text',flush=True)


def cold(disk):
    with Desk('word-reboot',source=None,efi=True,chipset='q35',disk=disk,mem=256) as v:
        v.ready();v.launch('yazı')
        for name,expected in [('Seyir.docx','attached=1'),('Kopya.odt','attached=1'),('Kaynak.docx','id=9 attached=0 length=86')]:
            mark=len(v.read())
            open_local(v,13);from_path(v,'/Belgeler/'+name,'Yazı')
            v.wait(expected,17,mark);v.clean_shot(name.split('.')[0])
        assert 'PANIC' not in v.read()
    print('PASS cold UEFI stored files and untouched original',flush=True)


def main():
    if '--reuse' not in sys.argv:run('sata',256,'word')
    disk=WORK/'word-edit.raw'
    base=WORK/'word-imported.raw'
    if '--cold' not in sys.argv:
        if '--author' not in sys.argv:
            shutil.copyfile(WORK/'word-install.raw',base)
            imported(base)
        shutil.copyfile(base,disk)
        author(disk)
    cold(disk)

if __name__=='__main__':main()
