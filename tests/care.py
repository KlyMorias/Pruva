"""Exercise the profile checker and copy-on-write defragmenter in QEMU."""
import hashlib
import mmap
import struct
import re
import shutil
import subprocess
import sys

from exchange import digest
from install import opts, run
from interact import Desk
from machine import WORK

BLOCK = 65536
SIZES = (196, 173, 17)


def files(folder):
    card = folder / 'source.img'
    with card.open('wb') as stream:
        stream.truncate(48 << 20)
    subprocess.run(['mkfs.fat', '-F', '16', '-n', 'YER', card], check=True)
    checks = []
    for i, count in enumerate(SIZES):
        name = folder / f"{'ABC'[i]}.bin"
        data = b''.join(bytes([(j + 31 * i) % 251]) * BLOCK for j in range(count))[:-7]
        name.write_bytes(data)
        checks.append(hashlib.sha256(data).hexdigest())
        subprocess.run(['mcopy', '-i', card, name, '::/'], check=True)
    return card, checks


def open_care(v):
    offset = len(v.read())
    v.launch('ayar')
    v.key('6', .46)
    v.key('f7', .37)
    v.wait('Care: available=', 10, offset)
    return report(v.read()[offset:])


def report(log):
    values = re.findall(r'Care: available=(\d+) retained=(\d+) largest=(\d+) after=(\d+) moves=(\d+)', log)
    assert values, log[-800:]
    return tuple(map(int, values[-1]))


def fixture(bus, disk, card):
    drive = opts(bus, disk)
    drive.setdefault('extra', []).extend([
        '-drive', f'file={card},format=raw,id=card,if=none,readonly=on',
        '-device', 'usb-storage,drive=card,bus=xhci.0'])
    with Desk('care-' + bus + '-prepare', source=None, **drive) as v:
        v.ready()
        v.launch('aktar')
        v.wait('Exchange: FAT16 source=0 entries=3', 8)
        v.key('ctrl-a', .36)
        v.key('ret', .25)
        v.wait('Exchange: group published items=4 root=9', 80)
        v.wait('PruvaFS: saved generation=3', 12)
        v.key('alt-f4', .42)
        v.key('meta_l-e', .48)
        v.key('ctrl-l', .32)
        v.text('/Belgeler/YER\n')
        v.wait('Files: location id=9 folder=1', 10)
        v.key('home', .34)
        v.key('delete', .4)
        v.wait('Files: trash count=1', 6)
        v.click(393, 505)
        v.key('ctrl-a', .35)
        v.key('delete', .45)
        v.shot('purge')
        v.key('ret', .6)
        v.key('alt-f4', .45)
        free, retained, largest, expected, moves = open_care(v)
        v.clean_shot('before')
        print('Before', bus, free, retained, largest, expected, moves, flush=True)
        assert retained == SIZES[0] * BLOCK and moves == 2
        assert free == largest and expected == free + retained
        v.key('f6', .45)
        v.wait('Care: confirmation', 10)
        v.key('ret', .44)
        assert 'Care: started' not in v.read()
        v.clean_shot('approval')
        v.key('esc', .42)
        assert 'PANIC' not in v.read()
        return expected


def damaged(label, bus, disk):
    # Flip a byte in B.bin on a disposable copy. Locate the exact first
    # store record by trailer fields, rather than assuming a partition LBA.
    copy = disk.parent / 'damaged.raw'
    shutil.copyfile(disk, copy)
    with copy.open('r+b') as stream, mmap.mmap(stream.fileno(), 0) as data:
        trailer = -1
        while True:
            trailer = data.find(b'PRVOBJ01', trailer + 1)
            assert trailer >= 0, 'Missing data record'
            if trailer % 512 == 0 and struct.unpack_from('<4I', data, trailer+40) == (
                    0, SIZES[1] * BLOCK - 7, BLOCK, 0):
                break
        assert trailer >= BLOCK
        data[trailer - BLOCK + 433] ^= 1
    before = digest(copy)
    with Desk(label + '-damaged', source=None, **opts(bus, copy)) as v:
        v.ready()
        open_care(v)
        v.key('f6', .36)
        v.key('spc', .28)
        v.key('ret', .45)
        v.wait('Care: stopped pack=1 verified=0 moved=0', 15)
        assert 'PruvaFS: saved' not in v.read() and 'PANIC' not in v.read()
        v.clean_shot('warning')
    assert before == digest(copy), 'Modified the damaged disk'
    copy.unlink()
    print('PASS', bus, 'damaged file stopped reorganization before first write', flush=True)


def test(bus):
    label = 'care' if bus == 'sata' else 'care-' + bus
    folder = WORK / (label + '-data')
    folder.mkdir(exist_ok=True)
    if '--reuse' not in sys.argv:
        run(bus, 512 if bus.endswith('4k') else 256, label)
    card, checks = files(folder)
    original = digest(card)
    disk = folder / 'target.raw'
    shutil.copyfile(WORK / (label + '-install.raw'), disk)
    expected = fixture(bus, disk, card)
    assert digest(card) == original
    damaged(label, bus, disk)
    baseline = digest(disk)
    with Desk(label + '-check', source=None, **opts(bus, disk)) as v:
        v.ready()
        assert open_care(v)[3] == expected
        v.click(v.w//2 + 65, v.h//2 + 209)
        v.wait('Care: done pack=0 verified=2 moved=0', 40)
        v.clean_shot('healthy')
        v.key('ret', .42)
        v.key('f6', .4)
        v.key('spc', .34)
        v.key('ret', .18)
        v.wait('Care: started pack=1', 8)
        v.key('esc', .35)
        v.wait('Care: cancelled', 8)
        assert 'PANIC' not in v.read()
    assert digest(disk) == baseline, 'A check or cancelled verification wrote to disk'
    print('PASS', bus, 'approval, read-only check and cancellation, byte-identical media', flush=True)
    with Desk(label + '-move', source=None, **opts(bus, disk)) as v:
        v.ready()
        open_care(v)
        v.key('f6', .42)
        v.key('spc', .34)
        v.key('ret', .26)
        v.wait('Care: started pack=1', 8)
        v.shot('progress', .37)
        v.wait('Care: done pack=1 verified=2 moved=2', 65)
        v.clean_shot('done')
        v.key('ret', .48)
        v.clean_shot('after')
        assert report(v.read()) == (expected, 0, expected, expected, 0)
    with Desk(label + '-cold', source=None, **opts(bus, disk)) as v:
        v.ready()
        assert 'recovered=0' in v.read()
        assert open_care(v) == (expected, 0, expected, expected, 0)
        v.key('esc', .42)
        v.key('alt-f4', .47)
        for i in (1, 2):
            v.key('meta_l-e', .47)
            v.key('ctrl-l', .32)
            v.text('/Belgeler/YER/' + 'ABC'[i] + '.bin\n')
            v.wait(f'Inspect: id={10+i}', 12)
            v.key('f5', .24)
            v.wait('Inspect: SHA256 ' + checks[i], 40)
            v.key('alt-f4', .44)
        assert 'PANIC' not in v.read()
    print('PASS', bus, 'larger contiguous span, remount, both independent SHA-256 digests', flush=True)


if __name__ == '__main__':
    for device in [arg for arg in sys.argv[1:] if not arg.startswith('-')] or ['sata']:
        test(device)
