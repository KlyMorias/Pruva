"""Cross-check the bare-metal ZIP code against Python zipfile/zlib."""
import io, random, struct, subprocess, sys, warnings, zipfile

D=zipfile.ZIP_DEFLATED
class Pipe(io.BytesIO):
    def seek(self,*args):raise io.UnsupportedOperation("pipe")

def pack(records,method=D,pipe=False,level=None):
    buf=Pipe() if pipe else io.BytesIO()
    with warnings.catch_warnings():
        warnings.simplefilter('ignore',UserWarning)
        with zipfile.ZipFile(buf,'w',method,compresslevel=level) as z:
            z.comment=b'Pruva interoperability'
            for name,data in records:z.writestr(name,data)
    return buf.getvalue()

def listing(blob):
    with zipfile.ZipFile(io.BytesIO(blob)) as z:
        assert z.testzip() is None
        return [(i.filename,z.read(i)) for i in z.infolist()]

def run():
    packets=[];valid=[]
    def put(raw,want):
        if want:valid.append(raw)
        packets.append(struct.pack('<II',len(raw),int(want))+raw)
    rng=random.Random(4)
    for pipe in (True,False):
        for method in (0,D):
            for n in (0,1,2,3,15,64,277,4097,65536,90769):
                names=[('Türkçe/',b''),('Türkçe/Gezi.txt',b'A'*n),('Dalga.bin',rng.randbytes(n))]
                put(pack(names,method,pipe),True)
    put(pack([]),True)
    put(pack([('long.bin',rng.randbytes(32768)*42),('zero.txt',b'\0'*1320128)]),True)
    put(pack([('words.txt',b'ABCABC ABCD x\n'*90000),('utf.txt','İzmir'.encode()*1568)]),True)
    for s in ['../k','/file','a//b','C:x','a/b/..','x/./y',' .',' a','x /y',
              'a\\b','a\nb','a./c','one/../two','a'*72,'x/'*17+'a','a\u202ef']:
        put(pack([(s,b'?')]),False)
    link=zipfile.ZipInfo('symlink');link.create_system=3;link.external_attr=0o120777<<16
    put(pack([(link,b'/somewhere')]),False)
    put(pack([('a',b'2'),('a',b'1')]),False)
    put(pack([('a/b',b'2'),('A',b'1')]),False)
    put(pack([('s',b'data')],zipfile.ZIP_BZIP2),False)
    put(pack([('x'+str(i),b'z') for i in range(129)]),False)
    put(pack([('large',b'X'*(8*1024*1024+1))]),False)
    ref=pack([('text.txt',b'Pruva'*100)])
    cen=ref.find(b'PK\x01\x02')
    for pos in [0,6,8,14,30,39,cen,cen+8,cen+10,cen+16,cen+20,cen+24,cen+42,cen+46]:
        b=bytearray(ref);b[pos]^=1;put(b,False)
    for cut in [1,4,10,len(ref)-1]:put(ref[:cut],False)
    data=subprocess.check_output([sys.argv[1]],input=b''.join(packets))
    at=saved=plain=0
    for z in valid:
        size,=struct.unpack_from('<I',data,at);at+=4
        out=data[at:at+size];at+=size
        assert listing(out)==listing(z)
        with zipfile.ZipFile(io.BytesIO(out)) as item:
            for e in item.infolist():
                saved+=e.file_size-e.compress_size
                plain+=e.file_size
    assert at==len(data) and saved>1200000
    print(f'PASS Python verified all {len(valid)} archives written in Pruva ({plain} bytes, {saved} bytes saved)')
if __name__=='__main__':run()
