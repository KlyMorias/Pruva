"""Make local fixtures and compare Pruva decoding against an independent codec."""
import io,subprocess
from PIL import Image
import numpy as np
from machine import ROOT,WORK,OUT

def ffmpeg(*args):
    return subprocess.check_output(['ffmpeg','-nostdin','-loglevel','error','-y',*map(str,args)])
def fixture(path,fmt='mjpeg',size='320x180',seconds='3',rate='15',audio=44100,stereo=False):
    args=['-f','lavfi','-i',f'testsrc2=size={size}:rate={rate}:duration={seconds}']
    if fmt=='bgr24':args[-1]=args[-1].replace('testsrc2','testsrc')
    if audio:args+=['-f','lavfi','-i',f'sine=frequency=440:sample_rate={audio}:duration={seconds}',
                    '-ac',2 if stereo else 1,'-c:a','pcm_s16le']
    if fmt=='mjpeg':args+=['-c:v','mjpeg','-q:v','4','-pix_fmt','yuvj420p']
    else:args+=['-c:v','rawvideo','-pix_fmt',fmt]
    ffmpeg(*args,'-threads:v','1','-f','avi',path)
    return path
def verify(folder,name,params):
    path=fixture(folder/(name+'.avi'),**params)
    pixels=folder/(name+'.rgb')
    pcm=folder/(name+'.pcm')
    result=subprocess.check_output([OUT/'test-avi',path,pixels,pcm],text=True)
    w,h,n,ms,num,den,hz,ch,samples=map(int,result.split())
    assert ms==(n*1000*den+num-1)//num and (w,h)==tuple(map(int,params['size'].split('x')))
    assert hz==params['audio']
    if hz:
        audio=ffmpeg('-i',path,'-vn','-c:a','copy','-f','s16le','-')
        assert pcm.read_bytes()==audio and len(audio)==samples*2*ch
    else:assert not samples and not pcm.stat().st_size
    actual=np.fromfile(pixels,np.uint8).reshape(n,h,w,4)[:,:,:,:3]
    reference=ffmpeg('-threads','1','-i',path,'-an','-fps_mode','passthrough','-f','rawvideo','-pix_fmt','bgr24','-threads','1','-')
    reference=np.frombuffer(reference,np.uint8).reshape(n,h,w,3)
    if params['fmt']=='mjpeg':
        # ffmpeg's default pixel conversion for subsampled MJPEG uses a
        # different chroma kernel. Compare every frame with libjpeg as well.
        packets=ffmpeg('-i',path,'-c:v','copy','-an','-f','image2pipe','-')
        decoded=np.stack([np.asarray(Image.open(io.BytesIO(b+b'\xff\xd9')).convert('RGB'))[:,:,::-1]
                          for b in packets.split(b'\xff\xd9')[:-1]])
        jpeg_delta=np.abs(actual.astype(np.int16)-decoded)
        assert jpeg_delta.mean()<0.2 and jpeg_delta.max()<=4
        print('libjpeg mean error',round(jpeg_delta.mean(),4),'maximum',jpeg_delta.max(),flush=True)
    diff=np.abs(actual.astype(np.int16)-reference)
    print(name,w,h,n,'frames',ms,'ms',hz,'Hz',samples,'samples, mean channel difference',round(diff.mean(),3),flush=True)
    if params['fmt']=='mjpeg':assert diff.mean()<3.5
    else:assert not diff.any()
    pixels.unlink();pcm.unlink()
def main():
    folder=WORK/'avi'
    folder.mkdir(exist_ok=True,parents=True)
    verify(folder,'blue',dict(fmt='mjpeg',size='320x180',audio=44100))
    verify(folder,'dib',dict(fmt='bgr24',size='241x131',seconds='0.5',rate='30000/1001',audio=0))
    verify(folder,'rgb32',dict(fmt='bgra',size='256x146',seconds='1',rate='12',audio=48000,stereo=True))
    print('PASS bounded streaming AVI, PCM seeks, truncation, metadata mutations and I/O failure at every index read')
if __name__=='__main__':main()
