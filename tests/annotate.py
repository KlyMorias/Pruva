"""Edit a real capture in an installed guest. Compare guest PNG and BMP
exports with a host-side lossless transform of the original framebuffer."""
import io
import shutil
import subprocess
import sys

from PIL import Image, ImageOps
from exchange import SHARE
from interact import Desk
from install import run
from machine import WORK
from picker import save, open_local, from_path


def export(v, idx, ext):
    mark=len(v.read())
    v.key('ctrl-e',.7)
    v.wait('Window open: Aktarım',9,mark)
    v.key('ret',.5)
    v.key('ret',.5)
    v.wait(f'Exchange: exported PRV{idx:05d}.{ext}',15,mark)
    v.key('alt-f4',.45)


def read(disk, name):
    data=subprocess.check_output(['mtype','-i',f'{disk}@@{SHARE}','::/'+name])
    return Image.open(io.BytesIO(data)).convert('RGB')


def main():
    if '--reuse' not in sys.argv:run('sata',256,'ink')
    disk=WORK/'ink-edit.raw'
    shutil.copyfile(WORK/'ink-install.raw',disk)
    with Desk('annotation',source=None,chipset='q35',disk=disk,extra=['-smp','3']) as v:
        v.ready()
        v.key('meta_l-v',.38);v.key('ret',.4);v.key('esc',.35)
        v.launch('hesap');v.text('8*15\n')
        v.wait('Calculator: result 120')
        v.clean_shot('reference')
        v.key('meta_l-shift-s',.55)
        v.move(1100,760);v.button(True);v.move(360,145,.48);v.button(False,delay=.5)
        v.wait('Capture: 741x616 id=9',8)
        v.key('alt-f4',.37);v.launch('çizim')
        v.key('ctrl-v',.5)
        v.wait('Paint: opened id=9 741x616 paste=1 scaled=0',8)
        v.key('tab',.3);v.clean_shot('tools');v.key('esc',.3)
        # 1440x900, normal window: 453x377 preview at 494,251
        ax,ay,bx,by=612,330,833,560
        left=(ax-494)*741//453
        top=(ay-251)*616//377
        right=(bx-494)*741//453+1
        bottom=(by-251)*616//377+1
        crop=(left,top,right,bottom)
        w,h=right-left,bottom-top
        v.key('c',.3);v.move(ax,ay);v.button(True);v.move(bx,by,.38)
        v.shot('crop');v.button(False,delay=.5)
        v.wait(f'frame=2 of=2 size={w}x{h}',6)
        v.key('ctrl-r',.43);v.wait(f'frame=3 of=3 size={h}x{w}',6)
        v.key('ctrl-m',.44);v.wait('frame=4 of=4',6)
        v.key('ctrl-z',.44);v.wait('frame=3 of=4',6)
        v.key('ctrl-y',.44);v.wait('frame=4 of=4',6)
        save(v,'Yansıma.png',3)
        v.wait(f'{h}x{w} PNG bytes=',8)
        v.clean_shot('mirrored')
        export(v,1,'PNG')
        mark=len(v.read())
        v.key('meta_l-v',.5);v.clean_shot('shot-history');v.key('ret',.6)
        v.wait('Paint: opened id=9 741x616 paste=1 scaled=0',8,mark)
        v.key('x',.29);v.drag(590,390,662,459)
        v.wait('frame=2 of=2 size=741x616',7)
        v.key('a',.22);v.drag(878,354,789,395)
        v.key('t',.23);v.click(813,322);v.text('Sonuç');v.key('ret',.5)
        v.wait('frame=4 of=4 size=741x616',6)
        v.clean_shot('caption')
        save(v,'Sonuç.png',3)
        export(v,2,'PNG')
        v.key('ctrl-p',.55);v.wait('Print: PDF',9);v.wait('Window open: Sayfa',7)
        v.key('alt-f4',.5);v.key('ctrl-shift-n',.4);v.text('713x389');v.key('ret',.6)
        v.wait('Paint: blank 713x389',8)
        v.key('f',.3);v.click(710,466)
        v.key('ctrl-s',.5);v.wait('713x389 BMP bytes=',8)
        export(v,1,'BMP')
        v.key('alt-f4',.46)
        assert 'PANIC' not in v.read()
    orig=Image.open(v.dir/'reference.png').convert('RGB').crop((360,145,1101,761))
    expected=ImageOps.mirror(orig.crop(crop).transpose(Image.Transpose.ROTATE_270))
    rotated=read(disk,'PRV00001.PNG')
    assert rotated.size==expected.size and rotated.tobytes()==expected.tobytes()
    result=read(disk,'PRV00002.PNG')
    assert result.size==orig.size
    assert result.crop((0,0,115,616)).tobytes()==orig.crop((0,0,115,616)).tobytes()
    assert result.crop((158,228,171,240)).getcolors(1)
    assert any(c==(20,95,213) for _,c in result.crop((500,80,685,250)).getcolors(40000))
    fill=read(disk,'PRV00001.BMP')
    assert fill.size==(713,389) and fill.getcolors()==[(713*389,(20,95,213))]
    with Desk('annotation-cold',source=None,chipset='q35',efi=True,disk=disk) as v:
        v.ready();v.launch('çizim');open_local(v,3);from_path(v,'/Resimler/Sonuç.png','Çizim')
        v.wait('741x616 paste=0 scaled=0',8)
        v.key('ctrl-c',.6);v.key('ctrl-n',.5);v.key('ctrl-v',.5)
        v.wait('741x616 paste=1 scaled=0',8)
        v.clean_shot('recovered')
    print('Paint PASS: native dimensions, clipboard, transforms, mosaic, captions, flood, PDF, cold EFI')

if __name__=='__main__':main()
