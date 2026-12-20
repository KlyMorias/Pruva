"""Multi-item drag between tabs and sidebars using real xHCI tablet events."""
from interact import Desk
import time

def hold(v,key,down):
    v.call('input-send-event',events=[{'type':'key','data':{'key':{'type':'qcode','data':key},'down':down}}])
    time.sleep(.14)

def test():
    with Desk('folders-tabs') as v:
        v.ready();v.key('ret',.53);v.key('meta_l-e',.51)
        v.click(382,372)
        v.key('home',.21);v.key('ctrl-c',.25);v.key('ctrl-v',.35)
        v.wait('Files: copy count=1 target=1',6)
        v.key('ctrl-t',.43)
        v.wait('Files: tab=2 of=2 dir=1',6)
        v.click(378,330)
        v.key('ctrl-tab',.45);v.wait('Files: tab=1 of=2 dir=1',6)
        v.key('ctrl-a',.48)
        v.move(598,355);v.button(True);v.move(660,308);v.move(927,223,.7)
        v.shot('over-tab');v.button(False,delay=.32)
        v.wait('Files: move count=2 target=4',6)
        mark=len(v.read())
        v.key('ctrl-tab',.54);v.wait('Files: tab=2 of=2 dir=4',6,mark)
        v.clean_shot('destination')
        hold(v,'ctrl',True)
        v.drag(596,357,379,373)
        hold(v,'ctrl',False)
        v.wait('Files: copy count=2 target=1',6)
        mark=len(v.read())
        v.drag(580,355,721,741)
        assert 'Files: move' not in v.read()[mark:]
        v.key('ctrl-w',.4);v.wait('Files: tab=1 of=1 dir=1',6,mark)
        v.key('ctrl-shift-t',.44);v.wait('Files: tab=2 of=2 dir=4',6,mark)
        v.key('ctrl-f',.37);v.text('notum');v.key('ctrl-shift-tab',.34)
        v.key('ctrl-tab',.38);v.clean_shot('search-preserved')
        v.key('ret',.5);v.wait('Window open: Notlar',6)
        v.key('alt-f4',.35);v.key('esc',.3)
        for _ in range(7):v.key('ctrl-t',.38)
        v.wait('Files: tab=8 of=8',6)
        v.clean_shot('limit')
        for _ in range(8):v.key('ctrl-w',.38)
        v.wait('Window closed: Dosyalar',6)
        assert 'PANIC' not in v.read()
    print('PASS eight folder tabs, drag, group, copy, close/reopen, navigation and saved search')
if __name__=='__main__':test()
