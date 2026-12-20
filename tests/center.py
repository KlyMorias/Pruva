"""Minimized player via the real glass control centre and mouse + keyboard."""
from interact import Desk
from machine import WORK
import time

def test():
    args=['-audiodev','none,id=silence','-device','ich9-intel-hda','-device','hda-duplex,audiodev=silence']
    with Desk('controls',extra=args) as v:
        v.ready();v.key('ret',.54);v.launch('dalga')
        v.wait('Window open: Dalga',5)
        v.key('meta_l-down',.45)
        v.key('meta_l-a',.4)
        v.click(1337,455,delay=.5)
        v.wait('Dalga: track=0',5)
        v.clean_shot('music')
        v.click(1337,455,delay=.4)
        v.click(1233,489,delay=.22)
        mark=len(v.read())
        v.key('spc',.42)
        v.wait('Dalga: track=0',5,mark)
        segment=v.read()[mark:].split(' pos=')[1].splitlines()[0]
        assert int(segment)>30000,segment
        v.click(1156,147)
        v.clean_shot('dark')
        v.click(1115,455,delay=.45)
        v.wait('Window open: Dalga',6,mark)
        v.clean_shot('returned')
        assert 'PANIC' not in v.read()
        print('Media controls: play, pause, seek, keyboard resume, dark look, return PASS')
if __name__=='__main__':test()
