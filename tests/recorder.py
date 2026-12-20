"""Drive the real ADC via a synthetic ALSA PCM, never host microphone
hardware. Verify WAVE data by decoding the guest's FAT16 export."""
import os
import subprocess
import shutil
import sys
import time
import wave
from contextlib import contextmanager

import numpy as np

from install import run
from interact import Desk
from machine import WORK,ROOT
from workbook import export,read


@contextmanager
def signal(directory):
    directory.mkdir(parents=True,exist_ok=True)
    plugin=directory/'libasound_module_pcm_pruvatone.so'
    subprocess.run(['gcc','-std=gnu11','-Wall','-Wextra','-Werror','-O2','-DPIC','-fPIC','-shared',
                    ROOT/'tests/virtual_mic.c','-o',plugin,'-l:libasound.so.2','-lm'],check=True)
    cfg=directory/'virtual.conf'
    cfg.write_text(f"""pcm.null {{ type null }}
pcm_type.pruvatone {{ lib "{plugin}" }}
pcm.generated {{ type pruvatone }}
""")
    old=os.environ.get('ALSA_CONFIG_PATH')
    try:
        os.environ['ALSA_CONFIG_PATH']=str(cfg)
        yield 'alsa,id=studio,in.dev=generated,out.dev=null,in.frequency=48000,out.frequency=48000'
    finally:
        if old is None:os.environ.pop('ALSA_CONFIG_PATH',None)
        else:os.environ['ALSA_CONFIG_PATH']=old



def test(master,hd,stereo):
    name='rec-'+('hda' if hd else 'ac97')+('-music' if stereo else '-voice')
    root=WORK/name
    target=WORK/(name+'.raw')
    shutil.copyfile(master,target)
    with signal(root) as device:
        args=['-audiodev',device]
        args+=['-device','ich9-intel-hda','-device','hda-duplex,audiodev=studio'] if hd else ['-device','AC97,audiodev=studio']
        with Desk(name,source=None,disk=target,chipset='q35',extra=args,mem=256) as v:
            v.ready()
            v.launch('ses kaydı')
            v.wait('Window open: Ses Kaydı',10)
            v.key('2' if stereo else '1',.39)
            v.clean_shot('idle')
            v.key('spc',.48)
            v.clean_shot('permission')
            v.key('esc',.4)
            assert 'Capture DMA: start' not in v.read()
            v.key('spc',.44)
            v.key('ret',.35)
            v.wait('Capture DMA: start',7)
            time.sleep(1.3)
            v.clean_shot('recording')
            v.key('spc',.55)
            v.wait('Recorder: pause',6)
            assert 'Capture DMA: stopped ok=1' in v.read()
            v.clean_shot('paused')
            time.sleep(.7)
            v.key('spc',.4)
            v.wait('Recorder: resume',6)
            time.sleep(1.25)
            v.key('s',.7)
            v.wait('Recorder: saved',10)
            v.clean_shot('saved')
            assert v.read().count('Capture DMA: stopped ok=1')==2
            export(v,'00001.WAV')
    data=read(target,'PRV00001.WAV')
    (root/'take.wav').write_bytes(data.getvalue())
    with wave.open(data) as w:
        print(name,w.getparams(),flush=True)
        rate=w.getframerate()
        samples=np.frombuffer(w.readframes(w.getnframes()),dtype='<i2').reshape(-1,w.getnchannels())
        assert rate==(48000 if stereo else 16000)
        assert w.getnchannels()==(2 if stereo else 1)
        assert 2<len(samples)/rate<9
        for c,x in enumerate(samples.T):
            print('peak',c,np.abs(x.astype(int)).max(),flush=True)
            block=x[rate//3:rate*4//3]
            amp=np.abs(np.fft.rfft(block*np.hanning(rate)))/(rate/4)
            tones=[(960,1250)[c]] if stereo else [960,1250]
            print('tones',amp.argsort()[-5:],amp[tones],flush=True)
            for f in tones:assert amp[f]>1400
    print('PASS',name,'cancel permission, start, pause, resume, close ADC, export stereo/voice',flush=True)


def privacy(master):
    root=WORK/'rec-privacy'
    target=WORK/'rec-privacy.raw'
    shutil.copyfile(master,target)
    with signal(root) as device:
        args=['-audiodev',device,'-device','ich9-intel-hda','-device','hda-duplex,audiodev=studio']
        with Desk('rec-privacy',source=None,disk=target,chipset='q35',extra=args,mem=256) as v:
            v.ready()
            v.launch('ses kaydı')
            v.wait('Window open: Ses Kaydı')
            v.key('spc',.46);v.key('ret',.38)
            v.wait('Capture DMA: start',8)
            v.key('meta_l-d',.72)
            v.clean_shot('hidden')
            v.key('meta_l-l',.58)
            v.wait('Session: screen locked',9)
            v.clean_shot('locked')
            assert 'Recorder: saved id=9' in v.read()
            assert v.read().index('Capture DMA: stopped ok=1')<v.read().index('Session: screen locked')
            v.key('ret',.65)
            v.wait('Session: unlocked',8)
            v.launch('ses kaydı')
            v.key('ret',.6)
            v.wait('Dalga: track=9 rate=16000 channels=1 bits=16',8)
            v.clean_shot('replayed')
            assert v.read().count('Capture DMA: start')==1
        with Desk('rec-efi',source=None,disk=target,chipset='q35',efi=True,extra=args) as v:
            v.ready();v.launch('ses kaydı')
            v.key('ret',.42)
            v.wait('Dalga: track=9 rate=16000 channels=1 bits=16',8)
            assert 'Capture DMA: start' not in v.read()
    print('PASS minimized capture, forced stop before lock, playback and cold EFI without ADC reactivation',flush=True)


def no_input():
    with Desk('rec-output',extra=['-audiodev','none,id=out','-device','ich9-intel-hda',
                                  '-device','hda-output,audiodev=out']) as v:
        v.ready();v.key('ret',.5);v.launch('ses kaydı')
        v.wait('Window open: Ses Kaydı')
        v.key('spc',.5);v.key('ret',.45)
        v.clean_shot('disabled')
        assert 'Capture DMA:' not in v.read() and 'HDA input:' not in v.read()
    print('PASS output-only controller cannot start recording',flush=True)


if __name__=='__main__':
    disk=WORK/'rec-install.raw' if '--reuse' in sys.argv else run('sata',256,'rec')
    if '--privacy' not in sys.argv:
        if '--ac' not in sys.argv:test(disk,True,True)
        if '--hd' not in sys.argv:test(disk,False,False)
    if '--hd' not in sys.argv and '--ac' not in sys.argv:
        privacy(disk)
        no_input()
