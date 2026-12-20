"""Exercise cancellable file I/O bigger than RAM pool and two cold boots."""
import array
import math
import shutil
import struct
import subprocess
import sys
import time
import wave
from machine import WORK
from install import run
from exchange import digest,SHARE
from interact import Desk

def fixtures(repo,scale=False):
    repo.mkdir(parents=True,exist_ok=True)
    data=repo/'Sample.bin'
    song=repo/'Morning.wav'
    # Include a short tail and force at least 256 distinct records.
    with data.open('wb') as f:
        for i in range(576 if scale else 264):f.write(struct.pack('<I',i)*16384)
        f.write(b'Pruva stream check.\n')
    hz=44100
    block=bytearray()
    for i in range(hz):
        block+=struct.pack('<hh',*(int(18500*math.sin(math.tau*k*i/hz)) for k in (330,880)))
    with wave.open(str(song),'wb') as f:
        f.setparams((2,2,hz,100*hz,"NONE",""))
        for _ in range(100):f.writeframesraw(block)
    path=repo/'stick.img'
    with path.open('wb') as f:f.truncate(80<<20)
    subprocess.run(['mkfs.fat','-F','32','-n','KAYNAK',path],check=True)
    for item in (data,song):subprocess.run(['mcopy','-i',path,item,'::/'],check=True)
    return data,song,path

def run_test(reuse=False,viewer=False,scale=False):
    if not reuse:run('sata',256,'large')
    repo=WORK/'large-data'
    data,song,card=fixtures(repo,scale)
    fingerprint=digest(card)
    disk=repo/'installed.raw'
    shutil.copyfile(WORK/'large-install.raw',disk)
    args=['-drive',f'file={card},format=raw,id=storage,if=none,readonly=on','-device','usb-storage,drive=storage,bus=xhci.0']
    with Desk('large-import',chipset='q35',source=None,disk=disk,extra=args) as v:
        v.ready()
        v.wait('PruvaStore: capacity=',5)
        v.launch('aktar')
        v.wait('Exchange: FAT32 source=0 entries=2',5)
        v.key('ret',.1)
        v.wait('Exchange: copying type=8',5)
        v.key('esc',.21)
        v.wait('Exchange: cancelled',5)
        assert 'Exchange: imported' not in v.read()
        print("Background transfer cancellation PASS",flush=True)
        v.key('ret',.22)
        v.shot('copy')
        v.wait(f'Exchange: imported type=8 bytes={data.stat().st_size}',75)
        v.wait('PruvaFS: saved generation=3',10)
        v.key('down',.3)
        v.key('ret',.18)
        v.wait('Exchange: copying type=6',5)
        v.key('meta_l-e',.36)
        v.wait('Window open: Dosyalar',8)
        v.key('alt-f4',.36)
        v.wait(f'Exchange: imported type=6 bytes={song.stat().st_size}',75)
        v.wait('PruvaFS: saved generation=4',10)
        v.clean_shot('completed')
        assert 'PANIC' not in v.read()
        print(v.read()[-680:],flush=True)
    assert fingerprint==digest(card)
    audio=repo/'output.wav'
    args=['-audiodev',f'wav,id=wave,path={audio},out.frequency=48000','-device','ich9-intel-hda','-device','hda-duplex,audiodev=wave']
    with Desk('large-export',chipset='q35',source=None,disk=disk,extra=args) as v:
        v.ready()
        v.wait('PruvaFS: mounted',4)
        v.launch('morning')
        v.wait('Dalga: track=10 rate=44100 channels=2 bits=16',15)
        v.clean_shot('streaming')
        time.sleep(1.3)
        v.key('end',.36);v.key('left',.36);v.key('spc',.50)
        v.key('alt-f4',.50)
        if viewer:
            v.launch('sample')
            v.wait('Inspect: id=9',5)
            v.key('end',.25)
            v.shot('last')
            v.key('f5',.4)
            v.wait('Inspect: SHA256 '+digest(data).hex(),45)
            v.clean_shot('digest')
            v.key('alt-f4',.4)
        v.launch('aktar');v.key('2',.3);v.key('down',.2)
        v.key('ret',.4);v.key('ret',.3)
        if scale:
            v.wait('Exchange: exporting bytes=',8)
            v.key('esc',.25)
            v.wait('Exchange: cancelled',6)
            assert 'Exchange: exported' not in v.read()
            mark=len(v.read())
            v.key('ret',.32);v.key('ret',.15)
            v.wait('Exchange: exporting bytes=',8,mark)
            v.key('meta_l-e',.28)
            v.wait('Window open: Dosyalar',8,mark)
            v.key('alt-f4',.32)
            v.shot('ongoing')
        v.wait('Exchange: exported PRV00001.BIN',95)
        v.clean_shot('exported')
        print(v.read()[-640:],flush=True)
        assert 'PANIC' not in v.read()
    copy=repo/'export.bin'
    subprocess.run(['mcopy','-o','-i',f'{disk}@@{SHARE}','::/PRV00001.BIN',copy],check=True)
    assert digest(copy)==digest(data)
    fat=repo/'verified-share.fat'
    with disk.open('rb') as f:
        f.seek(SHARE)
        fat.write_bytes(f.read(56<<20))
    subprocess.run(['fsck.fat','-nv',fat],check=True,stdout=subprocess.DEVNULL)
    with wave.open(str(audio)) as f:
        rate=f.getframerate()
        a=array.array('h',f.readframes(f.getnframes()))
        start=next(i//2 for i,s in enumerate(a) if abs(s)>300)+rate//8
        for ch,hz in enumerate((330,880)):
            samples=a[2*start+ch:2*(start+rate)+ch:2]
            cycles=sum(x<0<=y for x,y in zip(samples,samples[1:]))
            print('channel',ch,'peak',max(samples),'rate',rate,'cycles',cycles)
            assert max(samples)>750 and abs(cycles-hz)<hz*.08
    print('PASS PruvaStore 256 MiB SATA, async USB FAT32 import, cancel, multitasking, remount, 100s WAV, export SHA-256',data.stat().st_size,digest(data).hex())
if __name__=='__main__':run_test('--reuse' in sys.argv,'--viewer' in sys.argv,'--scale' in sys.argv)
