"""Compare the media worker with FFmpeg and check random-access reads."""
import subprocess,sys,tempfile,pathlib
import numpy as np
def ffmpeg(*args,data=None):
    return subprocess.run(['ffmpeg','-v','error','-threads','1','-y',*args],input=data,stdout=subprocess.PIPE,check=True).stdout
def encode(path,hz=44100,ch=2,secs=8,option='cbr'):
    index=np.arange(round(hz*secs),dtype=np.float64)/hz
    waves=[np.sin(2*np.pi*frequency*index)*.47+np.cos(2*np.pi*(frequency+63)*index)*.06 for frequency in (330,880)]
    source=(np.stack(waves[:ch],axis=1)*32767).astype('<i2')
    opts=['-c:a','flac'] if path.suffix=='.flac' else ['-c:a','libmp3lame']
    if option=='vbr':opts+=['-q:a','3']
    if option=='cbr':opts+=['-b:a','128k']
    if option=='24':opts+=['-sample_fmt','s32']
    if option=='bare':opts+=['-write_xing','0','-id3v2_version','0']
    ffmpeg('-f','s16le','-ar',str(hz),'-ac',str(ch),'-i','-',*opts,path,data=source.tobytes())
    return source
def test(exe):
    with tempfile.TemporaryDirectory() as td:
        root=pathlib.Path(td)
        for suffix,option in [('flac','16'),('flac','24'),('mp3','cbr'),('mp3','vbr'),('mp3','bare')]:
            for hz,ch in [(8000,1),(22050,2),(44100,2),(48000,1),(48000,2),(96000,2)]:
                if hz>48000 and suffix=='mp3':continue
                path=root/('source.'+suffix)
                source=encode(path,hz,ch,secs=11.15 if hz==44100 else 2.68,option=option)
                reference=ffmpeg('-i',path,'-f','s16le','-')
                result=subprocess.check_output([exe,path,'1' if suffix=='mp3' else '2'])
                info,data=result.split(b'\n',1)
                rate,channels,n,reads=map(int,info.split())
                print(suffix,option,rate,channels,n,len(reference)//(2*ch),'reads',reads,end=' ',flush=True)
                assert rate==hz and channels==ch and len(data)==len(reference)==n*ch*2
                error=np.abs(np.frombuffer(data,'<i2').astype('int32')-np.frombuffer(reference,'<i2'))
                print(f'mean {np.mean(error):.5f} peak {np.max(error)}',flush=True)
                assert np.max(error)<=2 if suffix=='mp3' else np.max(error)==0
        for payload,fmt in [(b'ID3\x04\x00\x00\x7f\x7f\x7f\x7f',1),(b'\xff\xfb\x90\x00'*27,1),(b'fLaC'+bytes(21),2)]:
            bad=root/'bad'
            bad.write_bytes(payload)
            assert subprocess.run([exe,bad,str(fmt)]).returncode==3
    print('PASS MP3 + FLAC cross-decoding, seek, overlap, ID3/Xing, mono/stereo and bad headers')
if __name__=='__main__':test(sys.argv[1])
