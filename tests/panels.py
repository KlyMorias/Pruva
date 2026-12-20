"""Exercise GOP automatic detection, a requested mode and invalid config."""
from machine import VM,WORK,OUT
from PIL import Image
import re,shutil,subprocess

def panel(w,h,request=None):
    args=[]
    for k,v in [('vgamem_mb',64),('xres',w),('yres',h)]:args+=['-global',f'VGA.{k}={v}']
    opts={}
    name='panel-%dx%d'%(w,h)
    if request is not None:
        name+='-manual'
        img=WORK/(name+'.img')
        shutil.copyfile(OUT/'Pruva.img',img)
        txt=WORK/(name+'.txt')
        txt.write_bytes(request)
        subprocess.run(['mcopy','-o','-i',str(img)+'@@1048576',txt,'::/EKRAN.TXT'],check=True)
        opts.update(image=img,source='img')
    with VM(name,efi=True,chipset='q35',extra=args,**opts) as v:
        v.wait('graphics ready',45)
        size=tuple(map(int,re.search(r'kernel / UEFI / (\d+)x(\d+)',v.read()).groups()))
        with Image.open(v.shot('boot')) as im:
            assert im.size==size
        v.key('ret',.55)
        v.wait('DESKTOP live',6)
        v.key('meta_l-shift-i',1.1)
        v.wait('Window open: Ayarlar',10)
        v.shot('style',.52)
        print('panel',w,h,'request',request,'GOP selected',size,flush=True)
        assert 'PANIC' not in v.read()
        return size
if __name__=='__main__':
    assert panel(3840,2160,b'\xef\xbb\xbf3840 x 2160\r\n')==(3840,2160)
    assert panel(2560,1440)==(2560,1440)
    assert panel(1920,1080)==(1920,1080)
    assert panel(1920,1080,b'8192x4096\n')==(1920,1080)
    assert panel(1366,768,b'2100x1290\n')==(1360,768)
    print('PASS manual 4K, automatic 1440p and 1080p, malformed and unavailable mode fallback')
