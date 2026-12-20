"""Create genuine blank files in desktop and folder context menus via HID."""
from interact import Desk


def test():
    with Desk('office-menu') as v:
        v.ready()
        v.key('ret',.8)
        v.wait('DESKTOP live',10)
        v.click(650,277,'right')
        v.clean_shot('menu')
        v.click(711,390)
        v.wait('attached=1 length=0 flags=0',9)
        v.text('Günlük')
        v.key('ctrl-s',.55)
        v.wait('Writer: saved',9)
        v.key('alt-f4',.5)
        v.key('meta_l-e',.65)
        v.wait('Window open: Dosyalar arg=0')
        v.key('home',.3)
        v.key('ret',.42)
        v.click(1012,559,'right')
        v.clean_shot('new-grid')
        for _ in range(3):
            v.key('down',.21)
        v.key('ret',.7)
        v.wait('Table: opened id=',8)
        v.text('Sahil')
        v.key('ret',.38)
        v.key('ctrl-s',.48)
        v.wait('Table: workbook id=',8)
        v.clean_shot('table')
        print('PASS created and edited DOCX on desktop and XLSX in folder')


if __name__=='__main__':
    test()
