"""Use the real Alt key down/up transitions and check the selected app."""
from interact import Desk
import time
def hold(v,key,down):
    v.call('input-send-event',events=[{'type':'key','data':{'down':down,'key':{'type':'qcode','data':key}}}])
    time.sleep(.20)
def test():
    with Desk('windows') as v:
        v.ready();v.key('ret',.6)
        v.key('meta_l-e',.6);v.key('meta_l-n',.6);v.key('meta_l-i',.6)
        for name in ['Dosyalar','Notlar','Ayarlar']:v.wait('Window open: '+name,5)
        hold(v,'alt',True);v.key('tab',.4)
        v.clean_shot('switch')
        v.key('tab',.5)
        hold(v,'alt',False)
        v.key('meta_l-left',.6)
        v.shot('snapped')
        v.key('alt-f4',.5)
        v.wait('Window closed: Dosyalar',5)
        v.key('meta_l-d',.5);v.shot('hidden')
        v.key('meta_l-d',.5)
        v.key('alt-tab',.65)
        v.key('alt-f4',.45)
        v.wait('Window closed: Notlar',5)
        v.key('ctrl-spc',.5);v.shot('launcher')
        print(v.read()[-340:])
if __name__=='__main__':test()
