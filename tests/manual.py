"""Navigate every page of the embedded PDF in a real guest."""
from interact import Desk
from machine import ROOT
import numpy as np,fitz
import time,sys
from PIL import Image,ImageChops
def verify(folder):
    with fitz.open(ROOT/'media/Pruva.pdf') as pdf:
        results=[]
        for i,p in enumerate(pdf,1):
            pix=p.get_pixmap(matrix=fitz.Matrix(739/720,462/450))
            raster=np.frombuffer(pix.samples,np.uint8).reshape(462,739,3)
            with Image.open(folder/f'{i}.png') as image:
                assert image.size==(1440,900)
                actual=np.asarray(image.convert('RGB').crop((350,214,1089,676)),np.int16)
            delta=np.abs(actual-raster).mean()
            results.append(round(float(delta),3))
            assert delta<6,(i,delta)
        print('PASS QEMU vs MuPDF mean channel errors for 9 pages',results,flush=True)
def test(efi=False):
    with Desk('manual-efi' if efi else 'manual',efi=efi,mem=256) as v:
        v.ready();v.key('ret',.6);v.launch('sayfa')
        v.wait('Window open: Sayfa',8);v.clean_shot('library')
        v.key('ret',.4);v.wait('Paper: pages=9 CPL=3',22)
        for i in range(1,10):
            if i>1:v.key('right',.25)
            result=v.wait(f'Paper: page={i} ',20)
            print([l for l in result.splitlines() if f'Paper: page={i} ' in l][-1],flush=True)
            v.shot(str(i),.35)
        v.key('ctrl-g',.28);v.key('4');v.key('ret',.4)
        mark=v.read().index('Paper: page=9 ')
        v.wait('Paper: page=4 ',22,mark)
        v.key('ctrl-f',.32);v.text("simge\n");v.wait("Paper: matches=",8)
        v.shot('found',.41)
        v.key('f3',.33);v.key('esc',.29)
        v.key('ctrl-a',.22);v.key('ctrl-c',.38);v.wait('Paper: copied bytes=',7)
        mark=len(v.read());v.key('r',.5);v.wait('angle=90',22,mark)
        v.clean_shot('rotated');mark=len(v.read())
        v.key("0",.53);v.wait('Paper: page=4 ',20,mark)
        v.shot("fit",.36)
        v.key('ctrl-s',.72)
        v.wait("Paper: manual saved id=9",12)
        v.key('alt-f4',.29);v.wait('Task released:',8)
        v.key('meta_l-n',.54);v.wait('Window open: Notlar',8)
        v.key('ctrl-v',.5);v.clean_shot('pasted')
        assert 'Task stopped' not in v.read() and 'Paper: error=' not in v.read()
        print(v.read()[-498:])
    verify(v.dir)
if __name__=='__main__':test('--efi' in sys.argv)
