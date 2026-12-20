"""Build an independent exFAT USB fixture and verify it with exfatprogs."""
from machine import ROOT,WORK,OUT
from interact import Desk
from install import run
from exchange import digest,SHARE
from pathlib import Path
import sys, mmap, struct, subprocess, hashlib, random, shutil
MESSAGE='İstanbul Boğazı\nBir çay, iki simit ve köpüklü bir deniz.\n'.encode()
DATA=random.Random(403).randbytes(9*1024*1024+2017)
SMALL=bytes([i%251 for i in range(235591)])
PARTIAL=SMALL[:73907]+bytes(len(SMALL)-73907)

def rotate(s,b):
    return (((s>>1)|((s&1)<<15))+b)&65535

class Volume:
    def __init__(self,m):
        self.m=m
        self.fat,self.fat_size,self.data,self.count,self.root=struct.unpack_from('<5I',m,80)
        self.block=1<<m[108]
        self.size=self.block<<m[109]
        self.fat*=self.block
        self.data*=self.block
        root=self.at(self.root)
        self.root_pos=root
        for p in range(root,root+self.size,32):
            t=m[p]
            if not t:
                self.root_pos=p
                break
            first,size=struct.unpack_from('<IQ',m,p+20)
            if t==0x81:self.bitmap=self.at(first)
            if t==0x82:self.upper=self.expand(self.at(first),size)
        self.begin=self.root+1
    def at(self,cl):
        return self.data+(cl-2)*self.size
    def expand(self,pos,size):
        encoded=iter(struct.unpack_from('<'+'H'*(size//2),self.m,pos))
        table=[]
        for code in encoded:
            if code==65535 and len(table)<65535:
                start=len(table);table.extend(range(start,start+next(encoded)))
            else:table.append(code)
        assert len(table)==65536
        return table
    def reserve(self,count,fragmented=False):
        first=self.begin;self.begin+=count
        assert self.begin<=self.count+2
        slots=list(range(first,self.begin))
        for cl in slots:self.m[self.bitmap+(cl-2)//8]|=1<<((cl-2)%8)
        if fragmented:
            slots=slots[::2]+slots[1::2]
            for cl,nxt in zip(slots,slots[1:]+[0xffffffff]):
                struct.pack_into('<I',self.m,self.fat+cl*4,nxt)
        return slots
    def record(self,name,first,length,folder=False,direct=True,valid=None):
        raw=name.encode('utf-16le')
        data=bytearray(32*(2+(len(raw)+29)//30))
        data[0:2]=bytes([0x85,len(data)//32-1])
        data[4]=0x10 if folder else 0x20
        for i in [8,12,16]:
            struct.pack_into('<I',data,i,((46<<9)|(6<<5)|14)<<16)
        data[32:36]=bytes([0xc0,3 if direct and length else 1,0,len(raw)//2])
        name_hash=0
        for (c,) in struct.iter_unpack('<H',raw):
            value=self.upper[c]
            name_hash=rotate(rotate(name_hash,value&255),value>>8)
        struct.pack_into('<H',data,36,name_hash)
        struct.pack_into('<Q',data,40,length if valid is None else valid)
        struct.pack_into('<IQ',data,52,first,length)
        for j in range(0,len(raw),30):
            pos=64+(j//30)*32;data[pos]=0xc1
            data[pos+2:pos+2+len(raw[j:j+30])]=raw[j:j+30]
        s=0
        for b in data[:2]+data[4:]:s=rotate(s,b)
        struct.pack_into('<H',data,2,s)
        return data
    def file(self,name,content,fragmented=False,valid=None):
        slots=self.reserve((len(content)+self.size-1)//self.size,fragmented)
        for i,cl in enumerate(slots):
            chunk=content[i*self.size:(i+1)*self.size];pos=self.at(cl)
            self.m[pos:pos+len(chunk)]=chunk
        return self.record(name,slots[0] if slots else 0,len(content),direct=not fragmented,valid=valid)
    def populate(self):
        folder=self.reserve(2)
        head=self.record('Ada Arşivi',folder[0],self.size*2,True)
        self.m[self.root_pos:self.root_pos+len(head)]=head
        text=self.file('Yolculuk notları.txt',MESSAGE)
        data=self.file('Gözlem.bin',DATA,fragmented=True)
        partial=self.file('Aralık.bin',SMALL,valid=73907)
        empty=self.file('Yeni boş.txt',b'')
        content=text+data+partial+empty
        # The primary is in the last entry of the first cluster, while
        # its secondary records are at the start of the next one.
        start=self.at(folder[0]);pos=start+self.size-32
        self.m[start:pos]=(bytes([0x05])+bytes(31))*(self.size//32-1)
        self.m[pos:pos+len(content)]=content
        assert len(content)<=self.size
        return pos
def fixture(shift=128,folder='xf',block=512):
    work=WORK/folder;work.mkdir(parents=True,exist_ok=True)
    path=work/f'usb{shift}.img'
    with path.open('wb') as f:f.truncate(64<<20)
    options=['-s',str(block)] if block!=512 else []
    subprocess.run(['mkfs.exfat','-L','Kıyı','-c',f'{shift}K',*options,str(path)],check=True,stdout=subprocess.DEVNULL)
    with path.open('r+b') as f,mmap.mmap(f.fileno(),0) as m:
        loc=Volume(m).populate()
    subprocess.run(['fsck.exfat','-n',str(path)],check=True)
    return path,loc

def main():
    if '--fixtures' in sys.argv:
        for n in [4,128]:
            path,loc=fixture(n)
            print(path,loc)
        fixture(128,'xf4',4096)
        return
    native='--native4k' in sys.argv
    suffix='4' if native else ''
    folder='xf'+suffix
    if '--reuse' not in sys.argv:run('sata',192,folder)
    path,_=fixture(128,folder,4096 if native else 512)
    before=digest(path)
    disk=WORK/folder/'system.raw'
    shutil.copyfile(WORK/(folder+'-install.raw'),disk)
    opts=',logical_block_size=4096,physical_block_size=4096' if native else ''
    with Desk('exfat'+suffix,chipset='q35',source=None,disk=disk,extra=[
            '-drive',f'file={path},format=raw,readonly=on,if=none,id=card',
            '-device','usb-storage,id=usbcard,drive=card,bus=xhci.0'+opts]) as v:
        v.ready();v.launch('aktar')
        v.wait('Exchange: exFAT source=0 entries=1 depth=0',15)
        if native:assert 'read-only block=4096' in v.read()
        v.key('ret',.5)
        v.wait('entries=4 depth=1',22)
        v.clean_shot('folder')
        for i,content in enumerate([MESSAGE,DATA,PARTIAL]):
            if i:v.key('down',.26)
            pos=len(v.read());v.key('ret',.35)
            v.wait(f'Exchange: imported type={8 if i else 2} bytes={len(content)}',45,pos)
            v.wait('PruvaFS: saved generation=',15,pos)
        v.clean_shot('copied')
        v.call('device_del',id='usbcard');v.wait('USB released',8)
        v.key('alt-f4',.6)
        assert 'PANIC' not in v.read()
    assert digest(path)==before
    with Desk('exfat-cold'+suffix,chipset='q35',source=None,disk=disk,efi=True) as v:
        v.ready()
        for term,content in [('gözlem',DATA),('aralık',PARTIAL)]:
            v.launch(term)
            v.key('f5',.4);v.wait('Inspect: SHA256 '+hashlib.sha256(content).hexdigest(),38)
            v.key('alt-f4',.4)
        v.launch('yolculuk');v.wait('Window open: Notlar',6)
        v.clean_shot('note')
        v.key('ctrl-e',.4);v.key('ret',.3);v.key('ret',.4)
        v.wait('Exchange: exported PRV00001.TXT',8)
    assert subprocess.check_output(['mtype','-i',f'{disk}@@{SHARE}','::/PRV00001.TXT'])==MESSAGE
    print('PASS exFAT read-only USB, UTF-16, multi-cluster directory, fragmented chain, uninitialised tail, cold EFI, independent digest')
if __name__=='__main__':main()
