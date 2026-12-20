"""Create sparse FAT fixtures with native sector sizes, MBR or GPT."""
import mmap
import struct
import subprocess
import sys
import uuid
import zlib

from exchange import digest
from interact import Desk
from machine import OUT, WORK

ROOT=WORK/'blocks'
PAYLOAD=bytes(range(251))*(739071//251)+bytes(range(739071%251))
FILE='İzmir Körfezi.bin'


def gpt(disk,block,start,count):
    entries=bytearray(128*128)
    guid=uuid.UUID('46f3483d-2a85-4eea-ae49-357f3bac6819').bytes_le
    entries[:16]=uuid.UUID('ebd0a0a2-b9e5-4433-87c0-68b6b72699c7').bytes_le
    entries[16:32]=uuid.UUID('9986f8c5-0374-4ff3-bcae-2ecdfe23ac03').bytes_le
    struct.pack_into('<QQQ',entries,32,start,start+count-1,0)
    end=len(disk)//block-1
    for head,other,part in [(1,end,2),(end,1,end-len(entries)//block)]:
        content=bytearray(struct.pack('<8sIIIIQQQQ16sQIII',b'EFI PART',0x10000,92,0,0,head,other,
                                      2+len(entries)//block,end-len(entries)//block-1,guid,part,
                                      128,128,zlib.crc32(entries)))
        struct.pack_into('<I',content,16,zlib.crc32(content))
        disk[head*block:head*block+len(content)]=content
        disk[part*block:part*block+len(entries)]=entries


def fixture(block,bits,kind):
    ROOT.mkdir(parents=True,exist_ok=True)
    src=ROOT/'payload.bin'
    src.write_bytes(PAYLOAD)
    path=ROOT/f'fat{bits}-{block}-{kind}.img'
    length=24<<20 if bits==16 else 288<<20
    start=0 if kind=='raw' else 1<<20
    with path.open('wb') as f:f.truncate(length+start)
    subprocess.run(['mkfs.fat','-F',str(bits),'-S',str(block),'-s','1','-n','KORFEZ',
                    '--offset',str(start//block),path,str(length//1024)],check=True,
                   stdout=subprocess.DEVNULL)
    drive=str(path)+(f'@@{start}' if start else '')
    subprocess.run(['mcopy','-i',drive,src,'::/'+FILE],check=True)
    assert subprocess.check_output(['mtype','-i',drive,'::/'+FILE])==PAYLOAD
    if start:
        with path.open("r+b") as f:f.truncate(length+2*start)
        with path.open('r+b') as f,mmap.mmap(f.fileno(),0) as image:
            mbr=start//block,length//block
            part=0x0c if bits==32 else 0x06
            if kind=='gpt':
                part=0xee
                mbr=1,len(image)//block-1
                gpt(image,block,start//block,length//block)
            image[446+4]=part
            struct.pack_into('<II',image,446+8,*mbr)
            image[510:512]=b'\x55\xaa'
    return path


def verify():
    args=[OUT/'test-blocks']
    for block,bits,kind in [(512,16,'mbr'),(1024,16,'raw'),(2048,16,'mbr'),
                            (4096,16,'gpt'),(4096,32,'gpt')]:
        path=fixture(block,bits,kind)
        args.extend([path,str(block),str(bits)])
    subprocess.run(args,check=True)


def vm():
    path=fixture(4096,32,'gpt')
    before=digest(path)
    with Desk('blocks4k',extra=[
        '-drive',f'file={path},if=none,id=native4k,readonly=on,format=raw',
        '-device','usb-storage,drive=native4k,bus=xhci.0,logical_block_size=4096,physical_block_size=4096']) as v:
        v.ready();v.key('ret',.66);v.launch('aktar')
        v.wait('read-only block=4096')
        v.wait('Exchange: FAT32 source=0 entries=1',15)
        v.clean_shot('files')
        v.key('ret',.4)
        v.wait('Exchange: imported type=8 bytes=739071',25)
        v.key('alt-f4',.7)
        v.launch('körfezi');v.key('f5',.35)
        v.wait('Inspect: SHA256 '+digest(ROOT/'payload.bin').hex(),15)
        v.clean_shot('bytes')
    assert digest(path)==before
    print('PASS native 4K, GPT, FAT32, UTF-16, read-only USB and exact binary copy')


if __name__=='__main__':
    if '--vm' in sys.argv:vm()
    else:verify()
