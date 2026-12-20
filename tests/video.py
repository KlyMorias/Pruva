"""End-to-end demux, isolated decoder, playback over HDA, capture and export."""
import subprocess, shutil, sys, time, wave, io
import numpy as np
from PIL import Image
from interact import Desk
from machine import WORK
from avi import fixture, ffmpeg
from exchange import digest, SHARE
from install import run

def prepare(data,large=False):
    data.mkdir(exist_ok=True,parents=True)
    movies=[fixture(data/'Film.avi')]
    path=data/'Kirli.avi'
    buf=bytearray(movies[0].read_bytes())
    off=buf.index(b'\xff\xd8',buf.index(b'movi'))
    buf[off]=0
    path.write_bytes(buf)
    movies.append(path)
    if large:
        movies.append(fixture(data/'Manzara.avi','bgr24','361x205','4','14',0))
        assert movies[2].stat().st_size > (8<<20)
    card=data/'films.img'
    with card.open('wb') as f:f.truncate(32<<20)
    subprocess.run(['mkfs.fat','-F','16','-n','PERDE',card],check=True)
    for item in movies:subprocess.run(['mcopy','-i',card,item,'::/'],check=True)
    return card,movies

def inspect_audio(sound):
    with wave.open(str(sound)) as w:
        assert w.getsampwidth()==2 and w.getnchannels()==2 and w.getframerate()==48000
        a=np.frombuffer(w.readframes(w.getnframes()),'<i2').reshape((-1,2)).astype(float)
    indices=np.where(np.abs(a[:,0])>120)[0]
    assert len(indices)>48000
    start=indices[0]
    signal=a[start:start+48000,0]
    peak=np.argmax(np.abs(np.fft.rfft(signal*np.hanning(signal.size))))
    print('HDA output',peak,'Hz,',len(indices)/48000,'s above threshold',flush=True)
    assert abs(peak-440)<=3 and np.array_equal(a[:,0],a[:,1]) and len(indices)>48000*2

def test(reuse,large=False):
    prefix='moviebig' if large else 'video'
    if not reuse:run('sata',224 if large else 128,prefix)
    repo=WORK/(prefix+'-data')
    disk=repo/'system.img'
    card,movies=prepare(repo,large)
    shutil.copyfile(WORK/(('sata' if reuse and not large else prefix)+'-install.raw'),disk)
    fingerprint=digest(card)
    record=repo/'hda.wav'
    options=['-drive',f'file={card},format=raw,id=storage,if=none,readonly=on','-device','usb-storage,drive=storage,bus=xhci.0',
        '-audiodev',f'wav,id=rec,path={record},out.frequency=48000','-device','ich9-intel-hda','-device','hda-duplex,audiodev=rec']
    with Desk(prefix,source=None,disk=disk,chipset='q35',extra=options) as v:
        v.ready();v.launch('aktar')
        v.wait(f'Exchange: FAT16 source=0 entries={len(movies)}',8)
        for i,item in enumerate(movies):
            if i:v.key('down',.22)
            mark=len(v.read())
            v.key('ret',.25)
            v.wait(f'Exchange: imported type=11 bytes={item.stat().st_size}',35,mark)
            v.wait(f'PruvaFS: saved generation={i+3}',20,mark)
        v.key('alt-f4',.35)
        v.launch('film.avi')
        v.wait('Movie: indexed frames=45 samples=132300 duration=3000',8)
        v.wait('Movie: first frame CPL=3',10)
        v.wait('Movie: displayed frame=0',7)
        v.clean_shot('paused')
        v.key('ctrl-right',.3)
        v.wait('Movie: displayed frame=1',6)
        v.key('ctrl-s',.5)
        v.wait(f'Movie: captured frame=1 id={9+len(movies)}',8)
        mark=len(v.read());v.key('home',.25)
        v.wait('Movie: displayed frame=0',6,mark)
        v.key('spc',.9)
        v.wait('Movie: play ms=0 PCM=1',8)
        v.shot('playing')
        v.wait('Movie: ended frames=45',22)
        v.key('f',.35);v.shot('fill')
        v.key('m');mark=len(v.read());v.key('spc',.42)
        v.wait('Movie: play ms=0 PCM=0',5,mark)
        v.key('spc',.3);v.wait('Movie: paused ms=',4,mark)
        v.key('esc',.5);v.shot('library')
        v.key('alt-f4',.25);v.launch('kirli')
        v.wait('Movie: stopped code=',9)
        v.shot('error')
        v.key('alt-f4',.25)
        if large:
            v.launch('manzara')
            v.wait('Movie: indexed frames=56 samples=0 duration=4000',15)
            v.wait('Movie: opening id=11 size=361x205',6)
            v.key('end',.75);v.wait('Movie: displayed frame=55',7)
            v.shot('raw')
            v.key('spc',.3);v.wait('Movie: ended frames=56',12)
            v.key('alt-f4',.3)
        v.launch('aktar')
        v.key('2',.45);v.key('end',.3);v.key('ret',.4);v.key('ret',.6)
        v.wait('Exchange: exported PRV00001.BMP',12)
        assert 'PANIC' not in v.read()
        print('\n'.join(x for x in v.read().splitlines() if 'Movie: ended' in x),flush=True)
    assert fingerprint==digest(card)
    bitmap=subprocess.check_output(['mtype','-i',f'{disk}@@{SHARE}','::/PRV00001.BMP'])
    pixels=np.asarray(Image.open(io.BytesIO(bitmap)).convert('RGB'),np.int16)
    jpg=ffmpeg('-i',movies[0],'-c:v','copy','-an','-f','image2pipe','-').split(b'\xff\xd9')[1]+b'\xff\xd9'
    ref=np.asarray(Image.open(io.BytesIO(jpg)).convert('RGB'))
    delta=np.abs(pixels-ref)
    assert delta.mean()<.2 and delta.max()<=4
    inspect_audio(record)
    print('Perde PASS, captured frame average error',round(delta.mean(),4),'maximum',delta.max(),flush=True)

if __name__=='__main__':test('--reuse' in sys.argv,'--large' in sys.argv)
