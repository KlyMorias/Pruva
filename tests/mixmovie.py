"""Two independent PCM clients, pause/close one while the other is running."""
import numpy as np
from machine import WORK
from avi import fixture,ffmpeg
from interact import Desk
import wave,subprocess
from exchange import digest

def check(hd):
    name='mix-film-'+('hda' if hd else 'ac97')
    base=WORK/name;base.mkdir(parents=True,exist_ok=True)
    sound=base/'Sinyal.wav'
    movie=fixture(base/'Film.avi',size='224x126',seconds='5',rate='12')
    ffmpeg('-f','lavfi','-i','sine=frequency=810:sample_rate=48000:duration=36','-ac','2',sound)
    card=base/'mixed.img'
    with card.open('wb') as f:f.truncate(32<<20)
    subprocess.run(['mkfs.fat','-F','16',card],check=True)
    for item in (sound,movie):subprocess.run(['mcopy','-i',card,item,'::/'],check=True)
    original=digest(card)
    record=base/'measured.wav'
    args=['-drive',f'file={card},format=raw,id=media,if=none,readonly=on','-device','usb-storage,drive=media,bus=xhci.0',
        '-audiodev',f'wav,id=mix,path={record},out.frequency=48000']
    args+=['-device','ich9-intel-hda','-device','hda-duplex,audiodev=mix'] if hd else ['-device','AC97,audiodev=mix']
    with Desk(name,extra=args) as v:
        v.ready();v.key('ret',.53);v.launch('aktar')
        v.key('ret',.73);v.wait('Exchange: imported type=6',25)
        v.key('down',.31);v.key('ret',.54);v.wait('Exchange: imported type=11',20)
        v.key('alt-f4',.34)
        v.launch('sinyal');v.wait('Dalga: track=9 rate=48000',10)
        v.key('meta_l-down',.42)
        v.launch('film.avi');v.wait('Movie: displayed frame=0',9)
        v.key('spc',1.13);v.wait('Movie: play ms=0 PCM=1',9)
        v.shot('both')
        v.wait('Movie: ended frames=60',18)
        v.key('alt-f4',1.5)
        assert 'Task stopped:' not in v.read() and 'PANIC' not in v.read()
        print([x for x in v.read().splitlines() if x.startswith(('Movie: ended','Dalga: track'))],flush=True)
    assert original==digest(card)
    with wave.open(str(record)) as f:
        x=np.frombuffer(f.readframes(f.getnframes()),'<i2')[::2].astype(float)
    half=24000
    # Look for intervals with both peaks followed by a continuation of
    # the first client after the second one has finished playing.
    states=[]
    for i in range(0,len(x)-half,half):
        powers=np.abs(np.fft.rfft(x[i:i+half]*np.hanning(half)))*4/half
        states.append(int(max(powers[400:411])>500)+2*int(max(powers[215:226])>600))
    print(name,'1=Dalga 2=Perde 3=both',states,flush=True)
    assert states.count(3)>=5
    first=states.index(3);end=len(states)-states[::-1].index(3)
    assert 1 in states[:first] and 1 in states[end:]
if __name__=='__main__':
    check(False);check(True)
