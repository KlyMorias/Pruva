"""The selection rectangle is also checked against the exported BMP."""
from interact import Desk
from machine import WORK
from install import run
from exchange import SHARE
from PIL import Image
import sys, io, shutil, subprocess

def capture(installed):
    options={}
    if installed:
        raw=WORK/'capture.raw'
        shutil.copyfile(WORK/'sata-install.raw',raw)
        options.update(disk=raw,source=None,chipset='q35')
    with Desk('capture' if installed else 'capture-live',**options) as v:
        v.ready()
        if not installed:v.key('ret',.5)
        v.launch('hesap')
        v.text('8*15\n')
        v.wait('Calculator: result 120')
        v.clean_shot('reference')
        v.key('meta_l-shift-s',.6)
        v.shot('prompt')
        v.move(1100,760)
        v.button(True)
        v.move(360,145,.6)
        v.shot('selection')
        v.button(False,delay=.6)
        v.wait('Capture: 741x616 id=9',8)
        v.shot('saved')
        if installed:
            v.launch('aktar')
            v.key('2',.5);v.key('end',.35)
            v.key('ret',.35);v.key('ret',.55)
            v.wait('Exchange: exported PRV00001.BMP',8)
        v.launch('galeri')
        v.key('left',.6)
        v.clean_shot('photo')
        v.key('print',.7)
        v.wait(f'Capture: {v.w}x{v.h}',8)
        print(v.read()[-350:])
    if installed:
        bitmap=subprocess.check_output(['mtype','-i',f'{raw}@@{SHARE}','::/PRV00001.BMP'])
        with Image.open(io.BytesIO(bitmap)) as photo,Image.open(v.dir/'reference.png') as source:
            assert photo.size==(741,616)
            assert source.convert('RGB').crop((360,145,1101,761)).tobytes()==photo.convert('RGB').tobytes()
    print('Capture PASS', 'bitmap exact pixel comparison' if installed else 'region and full screen',flush=True)
if __name__=='__main__':
    if '--live' in sys.argv:capture(False)
    else:
        if '--reuse' not in sys.argv:run('sata')
        capture(True)
