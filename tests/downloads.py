"""Real TCP, isolated HTTP or a disposable TLS trust store, two cold boots."""
from pathlib import Path
import hashlib
import os
import random
import shutil
import sys
import tempfile
import threading

from exchange import digest
from install import run
from interact import Desk
from machine import WORK
from net import make_certs, serve, Site, trusted_test_image


DATA = random.Random(3715).randbytes((9 << 20) + 317)
HASH = hashlib.sha256(DATA).hexdigest()
OFFER = f'Pusula: download offer bytes={len(DATA)}'


class Downloads(Site):
    def do_GET(self):
        self.server.paths.append(self.path)
        self.close_connection = True
        if self.path in ('/onay', '/indir', '/oku'):
            text = '<title>Kıyı</title><p>Farklı sekmede açık kalan sayfa.</p>'.encode()
            self.send_response(200)
            self.send_header('Content-Type', 'text/html')
            self.send_header('Content-Length', str(len(text)))
            self.end_headers()
            self.wfile.write(text)
            return
        self.send_response(200)
        self.send_header('Content-Type', 'application/octet-stream')
        self.send_header('Content-Disposition', 'attachment; filename="../../remote.pva"')
        self.send_header('Content-Length', str(len(DATA)))
        self.end_headers()
        try:
            # Ensure the first payload is nonempty and not aligned with the
            # record size. Avoid depending on OS buffering for cancellation.
            self.wfile.write(DATA[:713])
            self.wfile.flush()
            if not self.server.send_more.wait(50):
                return
            limit = len(DATA) if self.path == '/kiyi.bin' else 512 * 1024 + 5
            for pos in range(713, limit, 8191):
                self.wfile.write(DATA[pos:min(pos+8191, limit)])
            self.wfile.flush()
            if self.path == '/dur.bin':
                self.server.release_stop.wait(45)
        except (ConnectionError, OSError):
            pass


def begin(v, srv, scheme, name):
    old = len(v.read())
    srv.send_more.clear()
    v.key('ctrl-l', .32)
    v.text(f'{scheme}://10.0.2.2:{srv.server_port}/{name}.bin\n', .17)
    v.wait(OFFER, 20, old)
    assert 'transfer started' not in v.read()[old:]
    return old


def approve(v, srv, old):
    v.key('ctrl-s', .4)
    v.key('ret', .27)
    v.wait('Pusula: transfer started', 8, old)
    srv.send_more.set()


def read_in_other_tab(v, server, scheme, route):
    mark = len(v.read())
    v.key('ctrl-t', .37)
    v.wait('Pusula: tab=2 count=2', 6, mark)
    v.text(f'{scheme}://10.0.2.2:{server.server_port}/{route}\n', .107)
    v.wait('Reader:', 12, mark)
    v.clean_shot('second-' + route)
    v.key('ctrl-w', .45)
    v.wait('Pusula: tab=1 count=1', 6, mark)
    assert 'transfer cancelled' not in v.read()[mark:]
    assert 'saved file' not in v.read()[mark:]


def exercise(folder, trusted=False):
    scheme = 'https' if trusted else 'http'
    label = 'fetch-tls' if trusted else 'fetch'
    if trusted:
        make_certs(folder)
        image = trusted_test_image(folder)
        run('sata', 192, label, image=image)
    elif '--reuse' not in sys.argv:
        run('sata', 192, label)
    base = WORK / (label + '-install.raw')
    disk = WORK / (label + '-sample.raw')
    shutil.copyfile(base, disk)
    nic = ['-netdev', 'user,id=ns', '-device', os.getenv('NIC', 'e1000') + ',netdev=ns,id=lan']
    with serve(folder if trusted else None, Downloads) as server:
        server.send_more = threading.Event()
        server.release_stop = threading.Event()
        with Desk(label + '-decline', source=None, disk=disk, chipset='q35', net=True, extra=nic) as v:
            v.ready()
            v.wait('Network: DHCP ', 12)
            v.launch('pus')
            mark = begin(v, server, scheme, 'hayir')
            v.clean_shot('offer')
            read_in_other_tab(v, server, scheme, 'onay')
            assert not server.send_more.is_set()
            v.key('ctrl-s', .38)
            v.clean_shot('name')
            v.key('esc', .32)
            v.key('esc', .42)
            server.send_more.set()
            assert 'transfer started' not in v.read()[mark:] and 'saved file' not in v.read()
        assert digest(disk) == digest(base)
        print('PASS', scheme, 'no writes before approval, no ambient filename or second request', flush=True)
        with Desk(label + '-session', source=None, disk=disk, chipset='q35', net=True, extra=nic) as v:
            v.ready()
            v.wait('Network: DHCP ', 12)
            v.launch('pus')
            old = begin(v, server, scheme, 'dur')
            approve(v, server, old)
            v.wait('transfer first block verified', 20, old)
            read_in_other_tab(v, server, scheme, 'indir')
            assert not server.release_stop.is_set()
            v.clean_shot('cancel')
            v.key('esc', .45)
            v.wait('transfer cancelled', 7, old)
            server.release_stop.set()
            old = begin(v, server, scheme, 'yarim')
            approve(v, server, old)
            v.wait('transfer cancelled', 38, old)
            v.clean_shot('incomplete')
            assert 'PruvaFS: saved' not in v.read() and 'Pusula: saved file' not in v.read()
            print('PASS', scheme, 'cancelled and incomplete transfers not published', flush=True)
            old = begin(v, server, scheme, 'kiyi')
            v.key('ctrl-s', .4)
            v.key('ret', .27)
            v.wait('Pusula: transfer started', 8, old)
            read_in_other_tab(v, server, scheme, 'oku')
            assert not server.send_more.is_set()
            server.send_more.set()
            v.wait('transfer first block verified', 20, old)
            v.clean_shot('progress')
            v.key('ctrl-t', .38)
            v.wait('Pusula: tab=2 count=2', 6)
            v.key('ctrl-1', .4)
            v.wait(f'Pusula: saved file id=9 type=8 bytes={len(DATA)}', 170, old)
            v.wait('PruvaFS: saved generation=3', 10, old)
            v.clean_shot('saved')
            assert 'PANIC' not in v.read()
        assert server.paths == [
            '/hayir.bin', '/onay', '/dur.bin', '/indir', '/yarim.bin', '/kiyi.bin', '/oku'
        ], server.paths
    with Desk(label + '-cold', source=None, disk=disk, chipset='q35', efi=True) as v:
        v.ready()
        v.wait('generation=3', 8)
        v.key('meta_l-e', .47)
        v.key('ctrl-l', .32)
        v.text('/Belgeler/kiyi.bin\n')
        v.wait(f'Inspect: id=9 size={len(DATA)}', 8)
        v.key('f5', .24)
        v.wait('Inspect: SHA256 ' + HASH, 35)
        v.clean_shot('verified')
    print('PASS', scheme, 'single request per action, background download, cold UEFI, SHA-256', HASH, flush=True)


if __name__ == '__main__':
    WORK.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=WORK) as temp:
        exercise(Path(temp), '--trusted' in sys.argv)
