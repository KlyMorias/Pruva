"""Opt-in history across documents, calculator and file references."""
from machine import WORK
from interact import Desk
from install import run
from exchange import SHARE
import shutil,subprocess,sys

def main():
    if '--reuse' not in sys.argv:run('sata',192,'clip')
    disk=WORK/'clip-history.raw'
    shutil.copyfile(WORK/'clip-install.raw',disk)
    first='İzmir körfezinde gün doğumu'
    second='Rüzgar ve kıyı'
    with Desk('clipboard',chipset='q35',source=None,disk=disk,extra=['-smp','4']) as v:
        v.ready()
        v.key('meta_l-v',.44);v.wait('Pano: showing count=0 active=0',5)
        v.clean_shot('opt-in')
        v.key('ret',.4);v.wait('Pano: active=1 count=0',6)
        v.key('esc',.3)
        v.key('meta_l-n',.45);v.key('ctrl-n',.5)
        for i,text in enumerate((first,second)):
            v.key('ctrl-a',.25);v.text(text,.13)
            v.key('ctrl-a',.22);v.key('ctrl-c',.32)
            v.wait(f'Pano: recorded count={i+1} files=0',6)
        v.launch('hesap');v.text('18+24\n',.13)
        v.wait('Calculator: result 42',6)
        v.key('ctrl-c',.31);v.key('ctrl-c',.3)
        v.key('alt-f4',.4)
        v.key('ctrl-a',.23)
        v.key('meta_l-v',.33)
        v.wait('Pano: showing count=3 active=1',6)
        v.key('down',.24);v.key('spc',.28)
        v.wait('Pano: starred=1',6)
        v.clean_shot('history')
        v.text('İZMİR',.15);v.clean_shot('search');v.key('ret',.38)
        v.wait('Pano: restored files=0 target=2',6)
        v.key('ret',.23);v.key('meta_l-v',.35);v.key('tab',.34);v.key('ret',.3)
        v.key('ret',.3);v.key('meta_l-v',.35);v.text('42');v.key('ret',.36)
        v.clean_shot('text')
        v.key('ctrl-e',.45);v.key('ret',.4);v.key('ret',.35)
        v.wait('Exchange: exported PRV00001.TXT',10)
        v.key('alt-f4',.39)
        v.key('meta_l-e',.55);v.key('ctrl-l',.3);v.text('/Belgeler\n')
        v.wait('Files: location id=1 folder=1',6)
        v.key('home',.24);v.key('ctrl-x',.32)
        v.wait('Pano: recorded count=4 files=1',6)
        v.key('ctrl-l',.25);v.text('/Masaüstü\n')
        v.wait('Files: location id=4 folder=1',6)
        v.key('meta_l-v',.35);v.clean_shot('mixed');v.key('ret',.38)
        v.wait('Files: copy count=1 target=4',8)
        assert 'Files: move count=' not in v.read()
        v.key('meta_l-v',.32);v.key('delete',.33)
        v.wait('Pano: removed remaining=3',6)
        v.key('ctrl-delete',.4);v.wait('Pano: cleared remaining=1',6)
        v.clean_shot('pinned')
        v.key('meta_l-l',.6);v.wait('Session: screen locked',8)
        pos=len(v.read());v.key('ret',.55);v.wait('Session: unlocked',8,pos)
        v.key('meta_l-v',.35);v.wait('Pano: showing count=0 active=1',6,pos)
        v.clean_shot('wiped');v.key('f6',.34);v.wait('Pano: active=0 count=0',6,pos)
        assert 'PANIC' not in v.read() and first not in v.read()
    out=subprocess.check_output(['mtype','-i',f'{disk}@@{SHARE}','::/PRV00001.TXT'])
    assert out.decode()==first+'\n'+second+'\n42',repr(out)
    with Desk('clip-cold',efi=True,source=None,disk=disk,chipset='q35') as v:
        v.ready();v.key('meta_l-v',.4);v.wait('Pano: showing count=0 active=0',6)
    print('PASS opt-in, Turkish filter, pin, dedup, cross-app paste, file copy, clear, lock and cold boot')
if __name__=='__main__':main()
