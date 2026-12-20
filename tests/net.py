"""Exercise Pusula on an isolated loopback test page. No remote URL needed.
Optional --trusted builds a second image in .work with a disposable local CA,
leaving the normal image and production trust bundle untouched.
"""
from interact import Desk
from machine import ROOT,WORK
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
import gzip,os,threading,contextlib,tempfile,pathlib,subprocess,ssl,sys,datetime

PAGE="""<!doctype html><html lang="tr"><head><title>Pruva</title></head>
<body><h1>Ege’den notlar</h1>
<p>Pruva’nın sanal makinesinden bu satırları okuyorsun. Pusula, sayfayı ağ kartından aldı ve Türkçe karakterleri doğrudan ekrana çizdi.</p>
<h2>İlk durak</h2>
<p>Sabahın ilk ışıkları kıyıya ulaştığında deniz sakindi. Mavi yelkenleri açtık, rüzgârı dinledik ve adalara doğru yola çıktık.</p>
<p><a href="/ada">Bir sonraki adaya git</a></p>
<p>Bu bir bağlantı sınamasıdır. Metni Belgeler’e kaydetmek için Ctrl + S’ye bas.</p>
<script>SHOULD_NOT_BE_VISIBLE</script>
</body></html>""".encode()
SECOND="<h1>İkinci ada</h1><p>Bağlantı çalışıyor.</p>".encode()
class Site(BaseHTTPRequestHandler):
    protocol_version="HTTP/1.1"
    def log_message(self,*args):pass
    def do_GET(self):
        self.server.paths.append(self.path)
        if self.path=='/':
            self.send_response(302)
            self.send_header('Location','/metin')
            self.send_header('Content-Length','0')
            self.end_headers()
            return
        body=SECOND if self.path=='/ada' else PAGE
        self.send_response(200)
        self.send_header('Content-Type','text/html; charset=utf-8')
        if 'gzip' in self.headers.get('Accept-Encoding',''):
            body=gzip.compress(body)
            self.send_header('Content-Encoding','gzip')
        self.send_header('Transfer-Encoding','chunked')
        self.end_headers()
        for i in range(0,len(body),57):
            content=body[i:i+57]
            self.wfile.write(b'%X\r\n'%len(content)+content+b'\r\n')
        self.wfile.write(b'0\r\n\r\n')
        self.wfile.flush()
        self.close_connection=True

@contextlib.contextmanager
def serve(directory=None, handler=Site):
    with ThreadingHTTPServer(('127.0.0.1',0),handler) as srv:
        srv.paths=[]
        if directory:
            ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            ctx.minimum_version=ssl.TLSVersion.TLSv1_2
            ctx.load_cert_chain(directory/'server.crt',directory/'key')
            srv.socket=ctx.wrap_socket(srv.socket,server_side=True)
        worker=threading.Thread(target=srv.serve_forever,daemon=True)
        worker.start()
        try:yield srv
        finally:srv.shutdown();worker.join(3)

def make_certs(folder):
    from cryptography import x509
    from cryptography.x509.oid import NameOID,ExtendedKeyUsageOID
    from cryptography.hazmat.primitives import serialization as ser,hashes
    from cryptography.hazmat.primitives.asymmetric import ec
    start=datetime.datetime(2020,1,1,tzinfo=datetime.timezone.utc)
    finish=start.replace(year=2038)
    def cert(key,cn,ca=None,issuer=None):
        name=x509.Name([x509.NameAttribute(NameOID.COMMON_NAME,cn)])
        builder=(x509.CertificateBuilder().subject_name(name)
          .issuer_name(name if ca is None else ca.subject)
          .public_key(key.public_key()).serial_number(x509.random_serial_number())
          .not_valid_before(start).not_valid_after(finish)
          .add_extension(x509.BasicConstraints(ca=ca is None,path_length=None),critical=True))
        if ca is not None:
            # BearSSL's minimal validator handles DNS names, including the
            # QEMU slirp host alias used solely by this test.
            builder=(builder.add_extension(x509.SubjectAlternativeName([x509.DNSName(cn)]),False)
                     .add_extension(x509.ExtendedKeyUsage([ExtendedKeyUsageOID.SERVER_AUTH]),False))
        return builder.sign(issuer or key,hashes.SHA256())
    cak=ec.generate_private_key(ec.SECP256R1())
    ca=cert(cak,'Pruva disposable test CA')
    sk=ec.generate_private_key(ec.SECP256R1())
    server=cert(sk,'10.0.2.2',ca,cak)
    (folder/'root.pem').write_bytes(ca.public_bytes(ser.Encoding.PEM))
    (folder/'key').write_bytes(sk.private_bytes(ser.Encoding.PEM,ser.PrivateFormat.PKCS8,ser.NoEncryption()))
    (folder/'server.crt').write_bytes(server.public_bytes(ser.Encoding.PEM))

def trusted_test_image(temp):
    d=WORK/'local-ca'
    d.mkdir(exist_ok=True)
    subprocess.run([sys.executable,'scripts/anchors.py','--bundle',str(temp/'root.pem'),'--output',str(d/'anchors.inc')],cwd=ROOT,check=True)
    subprocess.run(['make','-s','-j4','OUT=.work/local-ca','CA_DIR=.work/local-ca','media'],cwd=ROOT,check=True)
    return d/'Pruva.iso'

def test(http,tls,trusted=False,image=None,adapter="e1000"):
    with Desk("network-trusted" if trusted else 'network-'+adapter,net=True,image=image,extra=[
          '-netdev','user,id=n0','-device',adapter+',netdev=n0,id=lan']) as v:
        v.ready()
        v.wait("Network: DHCP 10.0.2.15",14)
        v.key('ret',.45)
        v.launch('pus')
        v.wait('Window open: Pusula',5)
        v.clean_shot('pusula')
        if not trusted:
            v.text(f'http://10.0.2.2:{http.server_port}\n',.12)
            v.wait("Reader:",15)
            v.clean_shot('http')
            assert http.paths==['/','/metin'],http.paths
            assert 'HTTP 200 / %d bytes'%len(PAGE) in v.read()
            assert '1 links' in v.read()
            v.key('ctrl-d',.4)
            v.key('ctrl-s',.45)
            v.wait('Window open: Notlar',6)
            v.clean_shot('saved')
            v.key('alt-f4',.4)
            v.key('alt-left',.35)
            v.clean_shot('bookmarks')
        v.key('ctrl-l',.32)
        before=len(v.read())
        v.text(f'https://10.0.2.2:{tls.server_port}/ada\n',.12)
        if trusted:
            v.wait("Pusula: HTTPS 200",19,before)
            assert tls.paths==['/ada']
            v.clean_shot('trusted')
        else:
            v.wait('Pusula: TLS error 62',19,before)
            v.clean_shot('untrusted')
            assert not tls.paths
            v.call('set_link',name='lan',up=False)
            v.wait('Network: disconnected',4)
        print(v.read()[-680:],flush=True)
if __name__=='__main__':
    WORK.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=WORK) as folder:
        temp=pathlib.Path(folder)
        make_certs(temp)
        with serve() as http, serve(temp) as tls:
            test(http,tls,adapter=os.environ.get('NIC','e1000'))
            if '--trusted' in sys.argv:test(http,tls,True,trusted_test_image(temp))
