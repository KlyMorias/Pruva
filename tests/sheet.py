"""Spreadsheet editing and FAT interoperability via the actual OS."""
import csv
import io
import shutil
import subprocess
import sys
from machine import WORK
from install import run
from interact import Desk
from exchange import SHARE,digest

CSV=("Kalem;Miktar;Birim fiyat;Tutar\r\n"
    "Ulaşım;2;245,50;=B2*C2\r\n"
    "Konaklama;3;1650;=B3*C3\r\n"
    "Yemek;6;180;=B4*C4\r\n"
    "Müze;2;95;=B5*C5\r\n"
    "Rehber;1;450;=B6*C6\r\n")

def test(reuse=False):
    if not reuse:run('sata',192,'table')
    disk=WORK/'table-modified.raw'
    shutil.copyfile(WORK/'table-install.raw',disk)
    d=WORK/'table'
    d.mkdir(parents=True,exist_ok=True)
    src=d/'Gezi.csv'
    src.write_bytes(b'\xef\xbb\xbf'+CSV.encode())
    card=d/'card.img'
    with card.open('wb') as f:f.truncate(32<<20)
    subprocess.run(['mkfs.fat','-F','16','-n','TABLO',card],check=True)
    subprocess.run(['mcopy','-i',card,src,'::/'],check=True)
    before=digest(card)
    opts=['-drive',f'file={card},format=raw,if=none,readonly=on,id=flash','-device','usb-storage,drive=flash,bus=xhci.0']
    with Desk('table',chipset='q35',source=None,disk=disk,extra=opts) as v:
        v.ready()
        v.launch('aktar')
        v.wait('Exchange: FAT16 source=0 entries=1',5)
        v.key('ret',.53)
        v.wait('Exchange: imported type=9',8)
        v.click(901,661)
        v.wait('Table: opened id=9 rows=6 cols=4',8)
        v.key('ctrl-end',.36)
        v.key('ctrl-c',.27)
        v.key('down',.25)
        v.key('ctrl-v',.4)
        v.wait('Table: pasted 1x1',5)
        v.key('home',.3)
        for text in ['Seyir','4','70']:
            v.text(text,.12);v.key('tab',.19)
        v.key('down',.23)
        v.key('alt-equal',.4)
        v.wait('Table: sum row=8',5)
        v.key('home',.22);v.text('Toplam',.11);v.key('tab',.22)
        v.key('ctrl-home',.29);v.key('down',.2)
        for _ in range(3):v.key('shift-right',.16)
        for _ in range(5):v.key('shift-down',.15)
        v.key('ctrl-shift-up',.44)
        v.wait('Table: sorted count=6',5)
        v.clean_shot('sorted')
        v.key('ctrl-z',.38);v.key('ctrl-y',.4)
        v.key('ctrl-end',.25);v.key('ctrl-s',.72)
        v.wait('Table: saved id=9 rows=8 cols=4',6)
        v.clean_shot('total')
        v.key('alt-f4',.42);v.key('alt-f4',.4)
        v.key('alt-f4',.46)
        v.key('ret',.5)
        v.proc.wait(12)
        assert 'PANIC' not in v.read()
        print(v.read()[-790:],flush=True)
    assert digest(card)==before
    with Desk('table-reopen',source=None,disk=disk,chipset='q35') as v:
        v.ready()
        v.launch('gezi')
        v.wait('Table: opened id=9 rows=8 cols=4',7)
        v.key('ctrl-end',.45)
        v.clean_shot('saved')
        v.key('ctrl-shift-c',.46)
        v.key('meta_l-t',.45)
        v.text('echo ');v.key('ctrl-v',.2);v.key('ret',.55)
        v.shot('value')
        v.key('alt-f4',.45)
        v.key('ctrl-e',.53)
        v.key('ret',.44);v.key('ret',.46)
        v.wait('Exchange: exported PRV00001.CSV',10)
        print(v.read()[-480:],flush=True)
    doc=subprocess.check_output(['mtype','-i',f'{disk}@@{SHARE}','::/PRV00001.CSV'])
    rows=list(csv.reader(io.StringIO(doc.decode()),delimiter=';'))
    assert [r[0] for r in rows[1:7]]==['Konaklama','Müze','Rehber','Seyir','Ulaşım','Yemek'],rows
    assert all(rows[j-1][3]==f'=B{j}*C{j}' for j in range(2,8))
    assert rows[7]==['Toplam','','','=TOPLA(D1:D7)'],rows
    assert abs(sum(int(r[1])*float(r[2].replace(',','.')) for r in rows[1:7])-7441)<.0001
    print('PASS CSV import, formula copy, editing, sum, range sort, undo, power off, reopen and CSV export with references')
if __name__=='__main__':test('--reuse' in sys.argv)
