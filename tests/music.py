from interact import Desk
from machine import WORK
from array import array
import time,wave,sys
def test(hda=False):
    WORK.mkdir(exist_ok=True)
    path=WORK/('hd.wav' if hda else 'pruva.wav')
    args=['-audiodev',f'wav,id=wave,path={path}','-device','AC97,audiodev=wave']
    if hda:args=args[:2]+['-device','ich9-intel-hda','-device','hda-duplex,audiodev=wave']
    with Desk('hd-audio' if hda else 'sound',extra=args) as v:
        v.ready();v.key('ret',.5)
        assert ('Audio: HD Audio' if hda else 'Audio: AC’97') in v.read(), v.read()
        v.launch('müz')
        v.wait('Window open: Müzik',10)
        v.key('spc',1)
        v.clean_shot('music')
        time.sleep(1.5)
        v.key('spc',.35);v.key('ctrl-s',.3);v.key('ret',.6)
        v.key('alt-f4',.5)
        v.launch('rota');v.wait('Window open: Rota',12)
        v.shot('rota',.45)
        for i in range(25):
            if 'Rota solved' in v.read():break
            v.key('h',.145)
        v.wait('Rota solved',6);v.shot('win',.6)
        print(v.read()[-700:])
    with wave.open(str(path)) as w:
        a=array('h',w.readframes(w.getnframes()))
        print('audio',w.getparams(),'max',max(a),'nonsilent',sum(abs(i)>50 for i in a))
        assert max(a)>250 and sum(abs(i)>50 for i in a)>48000
if __name__=='__main__':test('--hda' in sys.argv)
