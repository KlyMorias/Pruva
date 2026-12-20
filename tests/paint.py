from interact import Desk
from PIL import Image

def test():
    with Desk('painting') as v:
        v.ready();v.key('ret',.4)
        v.launch('çizim')
        v.wait('Window open: Çizim',6)
        v.click(425,211)
        for a,b,c,d in [
            (713,307,713,526),(711,310,565,493),(565,493,711,493),
            (741,364,741,493),(742,365,850,493),(745,493,850,493),
            (544,524,881,524),(544,525,601,568),(601,568,817,568),(817,568,881,524)]:
            v.drag(a,b,c,d)
        v.clean_shot('sketch')
        v.key('ctrl-s',.4)
        v.click(1008,209)
        v.wait('Window open: Galeri',6)
        v.clean_shot('gallery')
        v.key('esc',.55);v.shot('album')
        print(v.read()[-400:])
        im=Image.open(v.dir/'sketch.png')
        print(im.getpixel((714,410)))
        assert im.getpixel((714,410))[2]>im.getpixel((714,410))[0]+80
if __name__=='__main__':test()
