"""Independent checks of the actual output bytes and the pre-boot CRC guard."""
from machine import OUT, WORK, VM
from pathlib import Path
import subprocess,struct,tempfile,binascii,re,time,sys
from concurrent.futures import ThreadPoolExecutor

def crc(block):return binascii.crc32(block)&0xffffffff
def check_header(data,lba):
    offset=lba*512
    head=bytearray(data[offset:offset+92])
    assert head[:8]==b'EFI PART'
    old=struct.unpack_from('<I',head,16)[0]
    head[16:20]=bytes(4)
    assert crc(head)==old
    table,n,size,checksum=struct.unpack_from('<QIII',head,72)
    assert n==128 and size==128
    entries=data[table*512:table*512+n*size]
    assert crc(entries)==checksum
    return entries
def verify():
    data=(OUT/'Pruva.img').read_bytes()
    assert data[510:512]==b'\x55\xaa' and len(data)==128*1024*1024
    front=check_header(data,1)
    assert check_header(data,len(data)//512-1)==front
    start,end=struct.unpack_from('<QQ',front,32)
    assert start==2048 and end==133119
    h=data[4131*512:4131*512+512]
    magic,total,first,ksize=struct.unpack_from('<4I',h)
    assert magic==0x32565250 and first==512 and ksize<4<<20
    expected,head_crc=struct.unpack_from('<II',h,72)
    assert head_crc==crc(h[:76])
    blob=data[4131*512:4131*512+total]
    assert expected==crc(blob[512:])
    with tempfile.TemporaryDirectory(dir=WORK) as d:
        esp=Path(d)/'esp.img'
        esp.write_bytes(data[start*512:(end+1)*512])
        for image in [esp,OUT/'iso/efi.img']:
            subprocess.run(['fsck.fat','-n',image],check=True)
            for name,payload in [('PRUVA.SYS',blob),('LISANS.TXT',(OUT/'LISANS.TXT').read_bytes()),
                         ('EFI/BOOT/BOOTX64.EFI',(OUT/'BOOTX64.EFI').read_bytes())]:
                result=subprocess.check_output(['mtype','-i',image,'::/'+name])
                assert result[:len(payload)]==payload and not any(result[len(payload):])
    iso=subprocess.check_output(['xorriso','-indev',OUT/'Pruva.iso','-report_el_torito','plain'],stderr=subprocess.DEVNULL)
    assert b'BIOS  y' in iso and b'UEFI  y' in iso
    print('Media: primary/backup GPT, EFI FAT16/FAT32, kernel CRC, license, El Torito: PASS')
def corrupt(efi):
    dest=WORK/('crc-uefi.img' if efi else 'crc-bios.img')
    # Copy just the occupied regions into a fresh sparse file.
    with (OUT/'Pruva.img').open('rb') as src,dest.open('wb') as fp:
        block=bytearray(src.read(32<<20))
        block[4131*512+512+45000]^=1
        fp.write(block)
        src.seek(-512*33,2);fp.seek(src.tell());fp.write(src.read())
    with VM('crc-'+('uefi' if efi else 'bios'),efi=efi,source='img',image=dest) as v:
        if efi:v.wait('bozuk ortam',30)
        else:
            # Read the VM's VGA text cells without relying on OCR.
            end=time.monotonic()+15
            console=''
            while time.monotonic()<end:
                raw=v.hmp('xp/320hx 0xb8000')
                console=''.join(chr(int(x,16)&255) for x in re.findall(r'0x([0-9a-fA-F]{4})\b',raw))
                if 'bozuk ortam' in console:break
                time.sleep(.2)
            assert 'bozuk ortam' in console,console[-280:]
        v.shot('error')
        assert 'PRUVA kernel' not in v.read()
    print('Guard rejected a corrupted kernel before entry:', 'UEFI' if efi else 'BIOS',flush=True)
if __name__=='__main__':
    WORK.mkdir(exist_ok=True)
    verify()
    if '--skip-boot' not in sys.argv:
        with ThreadPoolExecutor(2) as pool:list(pool.map(corrupt,[False,True]))
