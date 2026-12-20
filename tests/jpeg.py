"""Codec vectors. Feed synthetic RGB samples to libjpeg via Pillow, then
use its independent decoder as the reference for Pruva's own JPEG reader."""
from PIL import Image
import io,struct,sys,random

def make(w,h,progressive=False,sub=2,gray=False,rotate=1,restart=0,rgb=False,quality=87,noise=False):
    mode='L' if gray else 'RGB'
    size=w*h*(1 if gray else 3)
    if noise:
        data=random.Random(1729+size).randbytes(size)
    else:
        data=bytes((((i%w)*5+(i//w)*7)%256) for i in range(size)) if gray else bytes(
            q for y in range(h) for x in range(w)
            for q in ((x*5+y*3)%256,(x*(y+2)//9)%256,((x*3)^y)%256))
    exif=Image.Exif()
    exif[274]=rotate
    buf=io.BytesIO()
    with Image.frombytes(mode,(w,h),data) as src:
        src.save(buf,'JPEG',quality=quality,subsampling=sub,progressive=progressive,
                 optimize=progressive or restart>0,restart_marker_blocks=restart,exif=exif,keep_rgb=rgb)
    return buf.getvalue()

def emit(data,progressive,orientation):
    with Image.open(io.BytesIO(data)) as ref:
        ref.load()
        w,h=ref.size
        assert ref.getexif().get(274)==orientation
        src=ref.tobytes()
        if ref.mode=='L':src=bytes(x for value in src for x in [value]*3)
        assert len(src)==w*h*3
        sys.stdout.buffer.write(struct.pack('<5I',len(data),w,h,int(progressive),orientation)+data+src)

if __name__=='__main__':
    for progress in (False,True):
        for o in range(1,9):
            for k in range(4):
                emit(make(59,37,progress,k%3,k==3,o,(o%4)*3,noise=o%2==0),progress,o)
        for shape in [(1,1),(1,23),(9,8),(16,16),(31,2),(145,21),(301,128),(512,301)]:
            emit(make(*shape,progress,sub=2,rotate=6,restart=5),progress,6)
        for q in (1,45,99,100):
            emit(make(133,79,progress,sub=0,rgb=True,quality=q,noise=True),progress,1)
        emit(make(1,1,progress,gray=True),progress,1)
