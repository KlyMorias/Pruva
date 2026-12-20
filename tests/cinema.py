"""Validate Perde in live media, video clock, full screen, controls and master mute."""
from machine import WORK
from interact import Desk
from PIL import Image,ImageChops
import time,wave
import numpy as np

def run():
    sound=WORK/'cinema.wav'
    extra=['-audiodev',f'wav,id=wave,path={sound},out.frequency=48000','-device','AC97,audiodev=wave']
    with Desk('cinema',extra=extra,mem=256) as v:
        v.ready();v.key('ret',.63);v.launch('perde')
        v.wait("Window open: Perde",7);v.clean_shot("library")
        v.key('ret',.6)
        v.wait("Movie: indexed frames=270 samples=432000 duration=18000",8)
        v.wait('Movie: play ms=0 PCM=1',8)
        v.clean_shot("play")
        v.key('meta_l-f10',.5);v.wait("Movie: system mute=1 PCM=0",6)
        v.key('meta_l-f10',.55);v.wait("Movie: system mute=0 PCM=1",6)
        v.key('f11',.7);v.wait('Movie: full=1',6)
        v.shot('controls')
        v.shot('stage',2.45)
        with Image.open(v.dir/'stage.png') as stage:
            # 16:9 over 16:10, with the top and bottom letterbox clear of all overlays.
            assert len(stage.crop((0,0,v.w,35)).getcolors(1) or [])==1
            assert len(stage.crop((0,v.h-35,v.w,v.h)).getcolors(1) or [])==1
        v.move(760,422,.52);v.shot('wake')
        v.key('spc',.46);v.wait("Movie: paused ms=",7)
        v.key('esc',.56);v.wait('Movie: full=0',5)
        v.key('home',.5)
        v.key('ctrl-right',.43);v.wait('Movie: displayed frame=1\n',6)
        v.key('ctrl-s',.78);v.wait('Movie: captured frame=1 id=9',5)
        v.key('spc',.4);v.key('meta_l-ctrl-right',.42)
        assert v.read().count('Movie: paused ms=')>=2
        v.key('meta_l-ctrl-left',.54)
        v.key('alt-f4',.4)
        v.wait('Task released:',8)
        v.launch('film karesi');v.wait('Window open: Galeri',7)
        v.clean_shot('result')
        assert not any(w in v.read() for w in ('PANIC','Movie: stopped','Task stopped'))
        print('\n'.join(x for x in v.read().splitlines() if x.startswith('Movie:')),flush=True)
    with wave.open(str(sound)) as f:
        a=np.frombuffer(f.readframes(f.getnframes()),'<i2').reshape(-1,2)
        assert np.max(np.abs(a))>800 and np.count_nonzero(a[:,0]!=a[:,1])>24000
    print('PASS movie on AC97, full-screen overlay, keyboard & still image in memory')
if __name__=='__main__':run()
