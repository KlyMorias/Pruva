"""Turkish search and replacement across three UTF-8 lines, undo and export."""
import sys
import subprocess
import shutil
from machine import WORK
from interact import Desk
from install import run
from exchange import SHARE

def test(reuse=False):
    if not reuse:run('sata',192,'editor')
    disk=WORK/'editor-output.raw'
    shutil.copyfile(WORK/'editor-install.raw',disk)
    with Desk('editor',chipset='q35',source=None,disk=disk) as v:
        v.ready()
        v.key('meta_l-n',.42);v.key('ctrl-n',.5)
        v.wait('Window open: Notlar arg=9',6)
        v.text('İzmir\nizmir ve İZMİR\nSahil',.13)
        v.key('ctrl-h',.35);v.text('izmir',.14)
        v.key('ret',.4);v.key('shift-ret',.35);v.key('tab',.33)
        v.text('Kıyı',.13)
        v.clean_shot('find')
        v.key('ctrl-ret',.42)
        v.wait('Notes: replace all count=3',4)
        v.key('esc',.27);v.key('ctrl-z',.45)
        v.shot('undo')
        v.key('ctrl-y',.4)
        v.key('ctrl-g',.44);v.text('3');v.key('ret',.4)
        v.key('ctrl-delete',.25);v.text('Kum',.14)
        v.key('ctrl-shift-s',.45);v.text('Rapor.txt');v.key('ret',.7)
        v.wait('Notes: saved copy id=10',8)
        v.clean_shot('result')
        v.key('alt-f4',.36)
        v.launch('aktar');v.key('2',.3);v.key('end',.3)
        v.key('ret',.38);v.key('ret',.5)
        v.wait('Exchange: exported PRV00001.TXT',6)
        assert 'PANIC' not in v.read()
        print(v.read()[-450:])
    data=subprocess.check_output(['mtype','-i',f'{disk}@@{SHARE}','::/PRV00001.TXT'])
    assert data.decode()=='Kıyı\nKıyı ve Kıyı\nKum',data.decode()
    print('PASS Turkish editor, replace all, undo/redo, go to line, word deletion, save copy and FAT verification')

if __name__=='__main__':test('--reuse' in sys.argv)
