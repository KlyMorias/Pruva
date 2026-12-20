"""Shared Turkish path resolution, completion and contextual file actions."""
from interact import Desk

def test():
    with Desk('locations') as v:
        v.ready();v.key('ret',.48);v.key('meta_l-e',.55)
        v.key('ctrl-l',.24);v.text('/Bel');v.key('tab',.43)
        v.clean_shot('completion')
        v.key('ret',.37);v.wait('Files: location id=1 folder=1',6)
        v.key('home',.3);v.key('ctrl-shift-c',.3)
        v.key('ctrl-l',.25);v.key('ctrl-v',.37)
        v.clean_shot('path');v.key('ret',.4)
        v.wait('Files: location id=8 folder=0',6)
        v.wait('Window open: Notlar arg=8',6)
        v.key('alt-f4',.45)
        v.click(655,313,'right')
        v.clean_shot('actions')
        v.key('down',.36);v.key('ret',.39);v.key('ctrl-v',.39)
        v.wait('Files: copy count=1 target=1',8)
        v.key('ctrl-l',.35);v.text('../Masaüstü\n')
        v.wait('Files: location id=4 folder=1',7)
        v.key('ctrl-l',.33);v.text('/Eksik\n')
        v.key('esc',.25);v.key('alt-left',.3)
        v.key('home',.29);v.key('shift-f10',.42);v.key('ret',.52)
        v.wait('Window open: Notlar arg=9',6)
        assert 'PANIC' not in v.read()
        print('PASS typed, completed, copied Turkish paths, relative folders and right-click action menu')
if __name__=='__main__':test()
