"""Multiple live documents, search and explicit downloads in Pusula."""
from interact import Desk
from machine import ROOT,WORK
from net import serve,Site
from install import run
from exchange import SHARE
import sys,os,gzip,hashlib,random,shutil,subprocess
PHOTO=(ROOT/'media'/'Ege.png').read_bytes()
BIN=random.Random(1921).randbytes((1024<<10)+7)
BODY="""<h1>Kıyı günlüğü</h1><p>İzmir Körfezi boyunca derin mavi bir sabah.</p>
<h2>Datça</h2><p>İnce kumun ardında derin mavi bir koy var.</p>
<p><a href="/doga.png">Koyun fotoğrafını aç</a></p>
<p><a href="/kesit.bin">Örnek veri dosyasını getir</a></p>
<p><a href="/buyuk">Boyut sınırı</a></p>""".encode()
class Files(Site):
    def do_GET(self):
        self.server.paths.append(self.path)
        content,mime={
            '/':(BODY,'text/html'),
            '/doga.png':(PHOTO,'image/png'),
            '/kesit.bin':(gzip.compress(BIN),'application/octet-stream'),
            '/buyuk':(b'','image/png')
        }[self.path]
        self.send_response(200)
        self.send_header('Content-Type',mime)
        if self.path=='/kesit.bin':
            self.send_header('Content-Encoding','gzip')
            self.send_header('Content-Disposition','attachment; filename="ignored.bin"')
        self.send_header('Content-Length',str(len(content) if self.path!='/buyuk' else 600000000))
        self.end_headers()
        self.wfile.write(content)
        self.close_connection=True
def main():
    if '--reuse' not in sys.argv:run('sata',192,'browser')
    disk=WORK/'browser.raw'
    shutil.copyfile(WORK/'browser-install.raw',disk)
    with serve(handler=Files) as srv,Desk('tabs',source=None,disk=disk,chipset='q35',net=True,extra=[
        '-netdev','user,id=n0','-device',os.environ.get('NIC','e1000')+',netdev=n0']) as v:
        v.ready();v.wait('Network: DHCP ',12)
        v.launch('pus')
        v.text(f'http://10.0.2.2:{srv.server_port}\n',.13)
        v.wait('3 links',10)
        v.key('ctrl-f',.23);v.text('derin mavi');v.key('ret',.35)
        v.wait('Pusula: match=2 total=2',6)
        v.clean_shot('find')
        v.key('esc',.32)
        v.key('tab',.22);v.key('ctrl-ret',.3)
        v.wait('Pusula: tab=2 count=2',5)
        v.key('ctrl-tab',.31)
        v.wait(f'Pusula: file ready bytes={len(PHOTO)} preview=1',35)
        v.clean_shot('tab-one')
        v.key('ctrl-2',.3);v.clean_shot('picture')
        v.key('ctrl-s',.3);v.shot('ask');v.key('esc',.3)
        assert 'Pusula: saved file' not in v.read()
        v.key('ctrl-s',.4);v.key('ret',.32)
        v.wait('Pusula: saved file id=9 type=3',35)
        v.wait('PruvaFS: saved generation=3',10)
        v.key('ctrl-1',.29);v.key('tab',.24);v.key('ctrl-ret',.22)
        v.wait(f'Pusula: file ready bytes={len(BIN)} preview=0',30)
        v.clean_shot('document')
        v.key('ctrl-s',.4);v.key('ret',.25)
        v.wait('Pusula: saved file id=10 type=8',20)
        v.wait('PruvaFS: saved generation=4',10)
        v.key('ctrl-w',.34);v.key('ctrl-1',.29);v.key('tab',.23);v.key('ctrl-ret',.4)
        v.wait('Dosya için 512 MiB',10);v.clean_shot('limit')
        v.key('ctrl-w',.28)
        for _ in range(5):v.key('ctrl-t',.26)
        v.clean_shot('six')
        assert 'Pusula: tab=6 count=6' in v.read() and 'count=7' not in v.read()
        v.key('alt-f4',.4)
        assert 'PANIC' not in v.read() and srv.paths==['/','/doga.png','/kesit.bin','/buyuk'],srv.paths
        print(v.read()[-790:],flush=True)
    with Desk('tabs-cold',source=None,disk=disk,chipset='q35') as v:
        v.ready();v.launch('kesit')
        v.wait('Inspect: id=10',6);v.key('f5',.35)
        v.wait('Inspect: SHA256 '+hashlib.sha256(BIN).hexdigest(),18)
        v.key('alt-f4',.38);v.launch('doga')
        v.wait('Window open: Galeri',7);v.clean_shot('photos')
        v.key('ctrl-e',.4);v.key('ret',.35);v.key('ret',.4)
        v.wait('Exchange: exported PRV00001.PNG',25)
    copy=WORK/'from-pusula.png'
    subprocess.run(['mcopy','-o','-i',f'{disk}@@{SHARE}','::/PRV00001.PNG',copy],check=True)
    assert copy.read_bytes()==PHOTO
    print('PASS search, tab state, download consent, 512 MiB upper bound, PNG preview, gzip binary, remount, byte comparison')
if __name__=='__main__':main()
