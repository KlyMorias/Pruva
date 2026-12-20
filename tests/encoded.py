"""Real Ring 3 media worker with external FAT, disk store and virtual DACs."""
import shutil, subprocess, sys, time, wave
import numpy as np
from machine import WORK
from codec import encode
from exchange import digest
from install import run
from interact import Desk

def fixtures(repo):
    repo.mkdir(parents=True,exist_ok=True)
    mp3,flac,bad=(repo/name for name in ('Akinti.mp3','Burun.flac','Eksik.mp3'))
    encode(mp3,44100,2,22,'vbr')
    encode(flac,96000,2,14,'24')
    bad.write_bytes(b'\xff\xfb\x90\x00'*27)
    card=repo/'stick.img'
    with card.open('wb') as f:f.truncate(32<<20)
    subprocess.run(['mkfs.fat','-F','16','-n','SESLER',card],check=True)
    for item in (mp3,flac,bad):subprocess.run(['mcopy','-i',card,item,'::/'],check=True)
    return card,(mp3,flac,bad)

def verify(recorded):
    with wave.open(str(recorded)) as f:
        hz=f.getframerate()
        assert f.getnchannels()==2 and f.getsampwidth()==2 and hz==48000
        audio=np.frombuffer(f.readframes(f.getnframes()),'<i2').reshape(-1,2)
    start=np.where(np.max(np.abs(audio),axis=1)>150)[0][0]+hz//8
    samples=audio[start:start+hz,:]
    for channel,tone in enumerate((330,880)):
        data=samples[:,channel].astype(float)
        amplitude=np.sqrt(np.mean(data**2))
        spectrum=np.abs(np.fft.rfft(data*np.hanning(len(data))))
        peak=np.argmax(spectrum)*hz/len(data)
        print(recorded.name,channel,'rms',int(amplitude),'dominant Hz',peak,flush=True)
        assert abs(peak-tone)<4 and amplitude>1500
    assert np.count_nonzero(np.abs(audio[:,0])>150)>hz*1.65

def test(reuse=False):
    if not reuse:run('sata',192,'codec')
    repo=WORK/'codec-data'
    card,items=fixtures(repo)
    fingerprint=digest(card)
    disk=repo/'installed.raw'
    shutil.copyfile(WORK/'codec-install.raw',disk)
    args=['-drive',f'file={card},format=raw,id=storage,if=none,readonly=on','-device','usb-storage,drive=storage,bus=xhci.0']
    with Desk('codec-import',chipset='q35',source=None,disk=disk,extra=args) as v:
        v.ready();v.launch('aktar')
        v.wait('Exchange: FAT16 source=0 entries=3',8)
        for i,item in enumerate(items):
            if i:v.key('down',.21)
            v.key('ret',.25)
            v.wait(f'Exchange: imported type=6 bytes={item.stat().st_size}',32)
            v.wait('PruvaFS: saved generation='+str(i+3),12)
        v.clean_shot('saved')
    assert fingerprint==digest(card)
    for i,(name,fmt,rate,secs) in enumerate([('akinti','MP3',44100,22),('burun','FLAC',96000,14)]):
        recorded=repo/(name+'.wav')
        args=['-audiodev',f'wav,id=wave,path={recorded},out.frequency=48000']
        args+=['-device','ich9-intel-hda','-device','hda-duplex,audiodev=wave'] if i else ['-device','AC97,audiodev=wave']
        with Desk('codec-'+name,chipset='q35',source=None,disk=disk,extra=args) as v:
            v.ready();v.launch(name)
            v.wait('Codec: '+fmt+' ready',10)
            status=f'Dalga: track={9+i} rate={rate} channels=2 bits=16'
            v.wait(status,6)
            time.sleep(1.25)
            v.clean_shot('playing')
            v.key('spc',.3);v.key('end',.28);v.key('left',.28)
            mark=len(v.read());v.key('spc',.63)
            prefill=5120*rate//48000
            v.wait(status+' pos='+str((secs-3)*rate+prefill),6,mark)
            mark=len(v.read());v.key('home',.6)
            v.wait(status+' pos='+str(prefill),6,mark)
            v.key('alt-f4',.28)
            v.wait('Task released:',5)
            v.wait('Window closed: Dalga',5)
            mark=len(v.read());v.launch('eksik')
            v.wait('Task released:',7,mark)
            v.launch('hesap');v.text('3+12\n')
            v.wait('Calculator: result 15',5)
            assert 'PANIC' not in v.read() and 'Task exception' not in v.read()
            print(v.read()[mark-310:],flush=True)
        verify(recorded)
    print('MP3, FLAC, seek, store, isolated worker and malformed audio: PASS')
if __name__=='__main__':test('--reuse' in sys.argv)
