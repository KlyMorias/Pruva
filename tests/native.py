from interact import Desk
from PIL import Image,ImageChops
def test():
    with Desk('native') as v:
        v.ready();v.key('ret',.6)
        v.launch('yör')
        v.wait('Task first frame: CPL=3',15)
        v.clean_shot('saturn')
        v.key('3',.6);v.key('spc',.45)
        v.clean_shot('earth')
        mark=len(v.read())
        v.launch('kums')
        v.wait('Task first frame: CPL=3',15,mark)
        v.clean_shot('sand')
        v.key('delete',.8);v.shot('clean')
        v.key('2',.25)
        v.drag(580,345,910,327);v.clean_shot('water')
        v.key('alt-f4',.5);v.key('alt-f4',.35)
        print(v.read()[-650:])
        assert v.read().count('Task released:')==2
        assert 'Task stopped' not in v.read()
        for a,b in [('saturn','earth'),('clean','water')]:
            im1=Image.open(v.dir/(a+'.png'));im2=Image.open(v.dir/(b+'.png'))
            assert ImageChops.difference(im1,im2).getbbox()
if __name__=='__main__':test()
