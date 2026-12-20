"""Measure actual output levels from both emulated PCI audio controllers."""
from interact import Desk
from machine import WORK
import sys,subprocess,wave,math,array,time
def check(hd):
    name='master-'+('hda' if hd else 'ac97')
    base=WORK/name
    base.mkdir(exist_ok=True,parents=True)
    card=base/'signal.fat'
    src=base/'Sinyal.wav'
    out=base/'mix.wav'
    rate=48000
    with wave.open(str(src),'wb') as f:
        f.setparams((1,2,rate,rate*24,'NONE',''))
        buf=array.array('h',[round(15500*math.sin(math.tau*500*t/rate)) for t in range(rate)])
        for _ in range(24):f.writeframesraw(buf.tobytes())
    with card.open('wb') as f:f.truncate(16<<20)
    subprocess.run(['mkfs.fat','-F','16',card],check=True)
    subprocess.run(['mcopy','-i',card,src,'::/'],check=True)
    args=['-audiodev',f'wav,id=wave,path={out},out.frequency=48000','-drive',f'file={card},format=raw,if=none,readonly=on,id=card',
          '-device','usb-storage,drive=card,bus=xhci.0']
    args+=['-device','ich9-intel-hda','-device','hda-duplex,audiodev=wave'] if hd else ['-device','AC97,audiodev=wave']
    with Desk(name,extra=args) as v:
        v.ready();v.key('ret',.56);v.launch('aktar');v.key('ret',.65)
        v.wait('Exchange: imported type=6',15)
        v.click(901,661);v.wait('Dalga: track=9 rate=48000',8)
        time.sleep(1.2);v.key('meta_l-a',.48)
        v.click(1238,338,delay=1.25)
        v.wait('Mixer: level=50 muted=0',6)
        v.clean_shot('quick')
        v.click(1182,338,delay=1.25)
        v.wait('Mixer: level=25 muted=0',6)
        v.key('meta_l-f12',.38);v.wait('Mixer: level=30 muted=0',5)
        v.key('meta_l-f11',.38)
        v.key('meta_l-f10',.38);v.wait('Mixer: level=25 muted=1',5)
        v.key('meta_l-f10',.38)
        v.key('esc',.42);v.key('meta_l-i',.52);v.key('4',.32)
        v.clean_shot('device')
        print(v.read()[-440:],flush=True)
    with wave.open(str(out),'rb') as f:
        data=array.array('h',f.readframes(f.getnframes()))[::2]
        peaks=[max(abs(v) for v in data[i:i+rate//10]) for i in range(0,len(data)-rate//10,rate//10)]
        level=max(peaks)
        assert level>1000
        start=0
        for expected in [1,.5,.25]:
            good=[k for k,p in enumerate(peaks) if k>=start and abs(p/level-expected)<.035]
            assert len(good)>=5,(expected,peaks)
            start=good[4]+1
        print('PASS master gain 100/50/25%, hotkeys, mute',name,level,flush=True)
if __name__=='__main__':
    for hd in [True,False]:check(hd)
