"""Opt-in same-origin illustrations with real HTTP over the guest NIC."""
import io
import os
import threading
from PIL import Image
from interact import Desk
from machine import ROOT
from net import serve, Site

body = """<title>Kıyı rotası • Pruva</title>
<h1>Ege kıyılarında</h1>
<p>Bir yanda koyu mavi, diğer yanda kayaların arasındaki küçük patikalar.
Kıyı boyunca sabahın ilk saatlerinde yürümek için üç kısa rota seçtik.</p>
<img src='/koy.jpg?mevsim=yaz&amp;saat=8' alt='Sabah ışığında Ege kıyıları'>
<h2>Ufuk boyunca</h2><p>Gün batarken deniz fenerinin ardında kalan tepeleri izleyin.</p>
<img src='/ufuk.png' alt='Deniz fenerinden batıya bakış'>
<img src='/koy.jpg?mevsim=yaz&amp;saat=8' alt='Aynı koy, aynı kaynak'>
<img src='/wrong.png' alt='Kullanılamayan görsel'>
<img src='/redirect.png' alt='Dış bağlantı'>
<img src='/blank' width='1' height='1'>
<img src='//10.0.2.2:{port}/private' alt='Başka bir kaynak'>
<script><img src='/script.png'></script>""".encode()
buf = io.BytesIO()
Image.open(ROOT/'media/Ege.png').convert('RGB').resize((630,318)).save(buf,'JPEG',quality=92,progressive=True)
JPG = buf.getvalue()
PNG = (ROOT/'media/Ufuk.png').read_bytes()
opened = threading.Event()
released = threading.Event()

class Pictures(Site):
    def do_GET(self):
        self.server.paths.append(self.path)
        code = 200
        if self.path=='/slow.png':
            opened.set()
            released.wait(12)
        if self.path=='/redirect.png':
            code = 302
        content,mime = {
            '/':(body.replace(b'{port}',str(self.server.other).encode()),'text/html'),
            '/koy.jpg?mevsim=yaz&saat=8':(JPG,'image/jpeg'),
            '/ufuk.png':(PNG,'image/png'),
            '/wrong.png':(PNG[:140],'image/png'),
            '/redirect.png':(b'','image/png'),
            '/slow':(b"<img src='/slow.png'><img src='/unexpected.png'>",'text/html'),
            '/slow.png':(PNG,'image/png'),
        }.get(self.path,(b'','text/plain'))
        self.send_response(code)
        if code==302:
            self.send_header('Location',f'http://10.0.2.2:{self.server.other}/redirected.png')
        self.send_header('Content-Type',mime)
        self.send_header('Content-Length',str(len(content)))
        self.end_headers()
        try:self.wfile.write(content)
        except OSError:pass
        self.close_connection = True

def run():
    with serve(handler=Pictures) as srv, serve() as other, Desk('web-images',net=True,extra=[
         '-netdev','user,id=n0','-device',os.environ.get('NIC','e1000')+',netdev=n0']) as v:
        srv.other=other.server_port
        v.ready();v.wait('Network: DHCP 10.0.2.15',12)
        v.key('ret',.5);v.launch('pus')
        address=f'http://10.0.2.2:{srv.server_port}'
        v.text(address+'\n',.115)
        v.wait('Reader:',15)
        v.clean_shot('passive')
        assert srv.paths==['/'] and not other.paths
        v.key('ctrl-i',.35)
        v.wait('Pusula: pictures complete=4 shown=2 of=4',30)
        v.wait('Raster: CPL=3 630x318',3)
        v.wait('Raster: CPL=3 448x252',3)
        v.clean_shot('active')
        assert srv.paths==['/','/koy.jpg?mevsim=yaz&saat=8','/ufuk.png','/wrong.png','/redirect.png'],srv.paths
        v.key('pgdn',.3);v.clean_shot('second')
        v.key('home',.26);v.key('ctrl-i',.25);v.key('ctrl-i',.35)
        v.key('ctrl-f',.25);v.text('sabah ışığında');v.key('ret',.4)
        v.wait('Pusula: match=1 total=1',8)
        v.key('esc',.3);v.key('tab',.25);v.key('ctrl-ret',.3)
        v.wait(f'Pusula: file ready bytes={len(JPG)} preview=1',12)
        assert srv.paths[-1]==srv.paths[1] and len(srv.paths)==6
        v.key('ctrl-w',.4);v.key('ctrl-l',.3)
        pos=len(v.read());v.text(address+'/slow\n',.115)
        v.wait('Reader:',12,pos)
        v.key('ctrl-i',.32)
        assert opened.wait(4)
        v.key('ctrl-i',.3);released.set();v.key('ctrl-t',.5)
        v.key('ctrl-w',.4);v.key('alt-f4',.3)
        assert srv.paths[-2:]==['/slow','/slow.png'] and not other.paths,(srv.paths,other.paths)
        assert 'PANIC' not in v.read() and 'pictures complete' not in v.read()[pos:]
        print('PASS consent, same origin, redirect and tracker filtering, duplicate suppression, search, preview, cancel and two CPL3 formats')
if __name__=='__main__':run()
