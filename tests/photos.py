"""A camera-style progressive JPEG with restart markers and EXIF rotation.
All imports, rendering, wallpaper changes and exports run in the guest."""
from PIL import Image
import subprocess,shutil,sys,io
from install import run
from machine import WORK
from interact import Desk
from exchange import SHARE,digest

def vector():
    # Four independent corner signatures for checking the virtual display.
    w,h=1536,864
    rgb=[(210,35,45),(20,148,233),(252,183,43),(17,169,110)]
    b=bytes(k for y in range(h) for x in range(w)
            for k in rgb[int(x>=w//2)+int(y>=h//2)*2])
    e=Image.Exif();e[274]=6
    f=io.BytesIO()
    with Image.frombytes('RGB',(w,h),b) as img:
        img.save(f,'JPEG',quality=88,exif=e,progressive=True,restart_marker_blocks=13)
    return f.getvalue(),rgb

def verify(path,x0,x1,y0,y1):
    with Image.open(path) as image:
        for pt,expected in zip([(x0,y0),(x1,y0),(x0,y1),(x1,y1)],[2,0,3,1]):
            diff=max(abs(a-b) for a,b in zip(image.getpixel(pt),colours[expected]))
            assert diff<8,(pt,image.getpixel(pt),expected)

def test(reuse):
    global colours
    jpg,colours=vector()
    if not reuse:run('sata',192,'photo')
    raw=WORK/'photo-saved.raw';card=WORK/'photo-source.img'
    shutil.copyfile(WORK/'photo-install.raw',raw)
    with card.open('wb') as file:file.truncate(32<<20)
    subprocess.run(['mkfs.fat','-F','16','-n','KAMERA',card],check=True)
    name=WORK/'Pruva.jpeg'
    name.write_bytes(jpg)
    subprocess.run(['mcopy','-i',card,name,'::/'],check=True)
    before=digest(card)
    with Desk('photo',source=None,chipset='q35',disk=raw,extra=['-drive',
              f'file={card},format=raw,if=none,readonly=on,id=card','-device','usb-storage,drive=card,bus=xhci.0']) as v:
        v.ready()
        v.launch('aktar')
        v.wait('Exchange: FAT16 source=0 entries=1',5)
        v.key('ret',.6);v.wait(f'Exchange: imported type=3 bytes={len(jpg)}',20)
        v.click(901,661)
        v.wait('Gallery: JPEG 864x1536',20)
        v.clean_shot('vertical')
        verify(v.dir/'vertical.png',680,809,350,565)
        v.key('shift-4',.5);v.wait('Gallery: zoom=125',5)
        v.key('shift-4',.5);v.drag(744,492,744,584);v.clean_shot('zoom')
        v.key('0',.43)
        v.wait('Gallery: zoom=100',5)
        v.click(1082,238)
        v.wait('Gallery: wallpaper=9',8)
        v.shot('wall',.65)
        v.key('ctrl-e',.5);v.key('ret',.4);v.key('ret',.4)
        v.wait('Exchange: exported PRV00001.JPG',10)
        v.key('alt-f4',.45);v.key('alt-f4',.5);v.key('alt-f4',.53);v.key('ret',.45)
        v.proc.wait(15)
        print(v.read()[-650:])
    assert digest(card)==before
    assert subprocess.check_output(['mtype','-i',f'{raw}@@{SHARE}','::/PRV00001.JPG'])==jpg
    with Desk('photo-saved',source=None,disk=raw,chipset='q35') as v:
        v.ready()
        v.wait('Gallery: JPEG 864x1536',10)
        v.clean_shot('wall')
        verify(v.dir/'wall.png',218,1040,200,677)
        v.launch('galeri')
        v.clean_shot('grid')
        assert 'PANIC' not in v.read()
    print('PASS USB progressive JPEG orientation checked at four points, pan, zoom, wallpaper persisted and exact export')
if __name__=='__main__':test('--reuse' in sys.argv)
