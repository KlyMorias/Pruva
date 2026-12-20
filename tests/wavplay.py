"""Take a generated stereo signal through a real virtual USB drive and codec."""
import array,math,struct,sys,wave,subprocess,time
from machine import WORK
from exchange import digest
from interact import Desk

def test(hd=False):
    name='wav-hda' if hd else 'wav-ac97'
    dest=WORK/name
    dest.mkdir(parents=True,exist_ok=True)
    recorded=dest/'output.wav'
    src=dest/'SolSag.wav'
    card=dest/'card.img'
    rate=44100
    with wave.open(str(src),'wb') as w:
        w.setparams((2,2,rate,rate*5,"NONE",""))
        pcm=bytearray()
        for n in range(5*rate):
            pcm+=struct.pack('<hh',*(int(math.sin(n*r*math.tau/rate)*16000) for r in (330,880)))
        w.writeframes(pcm)
    with card.open('wb') as f:f.truncate(32<<20)
    subprocess.run(['mkfs.fat','-F','16','-n','KIYI',card],check=True)
    subprocess.run(['mcopy','-i',card,src,'::/SolSag.wav'],check=True)
    before=digest(card)
    args=['-audiodev',f'wav,id=wave,path={recorded},out.frequency=48000',
        '-drive',f'file={card},format=raw,if=none,readonly=on,id=card','-device','usb-storage,drive=card,bus=xhci.0']
    args+=['-device','ich9-intel-hda','-device','hda-duplex,audiodev=wave'] if hd else ['-device','AC97,audiodev=wave']
    with Desk(name,extra=args) as v:
        v.ready();v.key('ret',.5);v.launch('aktar')
        v.wait('Exchange: FAT16 source=0 entries=1',6)
        v.key('ret',.3)
        v.wait('Exchange: imported type=6',15)
        v.click(901,661)
        v.wait('Dalga: track=9 rate=44100 channels=2 bits=16',6)
        time.sleep(1.1);v.clean_shot('stereo');time.sleep(.5)
        v.key('spc',.46)
        v.key('right',.35);v.key('home',.35);v.key('spc',.7)
        v.key('spc',.25);v.key('ctrl-left',.4);v.key('spc',.3)
        v.wait('Dalga: track=0 rate=24000 channels=2 bits=16',4)
        v.key('right',.75);v.key('r',.25);v.key('down',.4)
        v.clean_shot('kiyida')
        v.key('alt-f4',.4);v.wait('Window closed: Dalga',4)
        print(v.read()[-490:])
    assert before==digest(card)
    with wave.open(str(recorded)) as f:
        rate=f.getframerate()
        assert f.getnchannels()==2 and f.getsampwidth()==2
        a=array.array('h',f.readframes(f.getnframes()))
        start=next(i//2 for i,s in enumerate(a) if abs(s)>300)+rate//8
        for ch,freq in enumerate((330,880)):
            samples=a[2*start+ch:2*(start+rate)+ch:2]
            cycles=sum(x<0<=y for x,y in zip(samples,samples[1:]))
            print('channel',ch,'peak',max(samples),'rate',rate,'cycles',cycles)
            assert max(samples)>750 and abs(cycles-freq)<freq*.05
    print('Direct WAV import, pause, seek, switch, stereo resampling and audio output: PASS')
if __name__=='__main__':test('--hda' in sys.argv)
