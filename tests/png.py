"""Independent reference decoding and generated binary format fixtures."""
from pathlib import Path
from PIL import Image
import struct,sys,zlib,io
def chunk(tag,payload):
    return struct.pack('>I',len(payload))+tag+payload+struct.pack('>I',zlib.crc32(tag+payload))
def fixture(kind,depth,channels):
    header=struct.pack('>IIBBBBB',37,23,depth,kind,0,0,0)
    preamble=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',header)
    if kind==3:
        preamble+=chunk(b'PLTE',bytes(i%256 for i in range(3*(1<<depth))))
        preamble+=chunk(b'tRNS',bytes([0,61,128,206][:1<<depth]))
    packed=zlib.compress(b''.join(bytes([y%5])+bytes((x*7+y*173)%256 for x in range((37*channels*depth+7)//8)) for y in range(23)))
    return preamble+b''.join(chunk(b'IDAT',packed[j:j+9]) for j in range(0,len(packed),9))+chunk(b'IEND',b'')
def send(data):
    with Image.open(io.BytesIO(data)) as src:
        if src.mode=='RGB':rgb=src.tobytes()
        else:
            rgba=src.convert('RGBA').tobytes()
            rgb=bytes((rgba[k+j]*rgba[k+3]+255*(255-rgba[k+3])+127)//255 for k in range(0,len(rgba),4) for j in range(3))
        sys.stdout.buffer.write(struct.pack('<III',len(data),*src.size)+data+rgb)
for f in ('Ege','Gece'):send(Path('media',f+'.png').read_bytes())
for kind,channels in [(0,1),(2,3),(3,1),(4,2),(6,4)]:
    for depth in ([1,2,4,8] if channels==1 else [8]):
        send(fixture(kind,depth,channels))
