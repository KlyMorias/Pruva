"""Move, focus and minimize real windows across the three virtual desktops."""
from interact import Desk

def test():
    with Desk('spaces') as v:
        v.ready();v.key('ret',.55)
        v.key('meta_l-e',.45);v.key('meta_l-n',.45)
        v.key('ctrl-shift-meta_l-right',.7)
        v.wait('Desktop: 2 moved=2 front=2',5)
        v.key('meta_l-i',.55)
        v.key('meta_l-ctrl-right',.45)
        v.wait('Desktop: 3 moved=-1 front=-1',5)
        v.key('meta_l-t',.5)
        v.key('meta_l-tab',.55)
        v.clean_shot('overview')
        x=(v.w-1088)//2+27+328-20
        y=(v.h-640)//2+82+184+52+20
        v.click(x,y)
        v.wait('Window moved: Dosyalar space=2',5)
        v.shot('moved')
        v.key('2',.6)
        v.wait('Desktop: 2 moved=-1',5)
        v.key('meta_l-d',.5);v.shot('hidden')
        v.key('meta_l-ctrl-right',.65)
        v.key('alt-f4',.6)
        v.wait('Window closed: Terminal',5)
        v.key('meta_l-ctrl-left',.5)
        v.key('meta_l-d',.45)
        v.shot('restored')
        v.key('alt-f4',.5)
        v.wait('Window closed: Ayarlar',5)
        v.key('alt-tab',.65)
        v.key('alt-f4',.6)
        v.wait('Window closed: Dosyalar',5)
        print(v.read()[-580:])
if __name__=='__main__':test()
