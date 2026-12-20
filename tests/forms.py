"""Local-only guest search. The HTTP server records every attempted request."""
from net import serve,Site
from interact import Desk
import os,urllib.parse

class Index(Site):
    def do_GET(self):
        self.server.paths.append(self.path)
        page=f"""<title>Seyir defteri</title><h1>Kıyı arşivi</h1>
        <p>Bir bölge seç ve arşivdeki gezi notlarını ara.</p>
        <form action="/ara?old=1">
        <input type=hidden name=lang value="tr&amp;az">
        <input name=q type=search placeholder="Bir yer yaz" required>
        <select name=yer aria-label="Bölge">
        <option value="tümü">Tümü</option><option value="ege">Ege</option></select>
        <input type=checkbox name=notlar aria-label="Yalnızca gezi notları">
        <button type=submit name="bul" value="evet">Arşivde ara</button></form>
        <form action="//10.0.2.2:{self.server.other}/escape">
        <input name=q><input type=submit></form>
        <form method=post><input type=password name=pw value=SECRET></form>
        <a href="/more">Diğer yazılar</a>"""
        if self.path.startswith('/ara?'):
            page="<title>Arama sonucu</title><h1>İzmir kıyılarında</h1><p>Çeşme • Gezi notları</p>"
        if self.path=='/more':
            page="<title>Not defteri</title><p>Notlar</p>"
        data=page.encode()
        self.send_response(200)
        self.send_header('Content-Length',str(len(data)))
        self.send_header('Content-Type','text/html; charset=utf-8')
        self.end_headers()
        self.wfile.write(data)
        self.close_connection=True

def run():
    with serve(handler=Index) as srv,serve() as other,Desk('web-forms',net=True,
            extra=['-netdev','user,id=n0','-device',os.getenv('NIC','e1000')+',netdev=n0']) as v:
        srv.other=other.server_port
        v.ready();v.wait('Network: DHCP 10.0.2.15',14)
        v.key('ret',.5);v.launch('pus')
        address=f'http://10.0.2.2:{srv.server_port}'
        v.text(address+'\n',.12)
        v.wait('Reader:',15)
        v.key('tab',.2);v.key('ret',.3)
        assert 'reviewing GET' not in v.read()
        v.text('çeşme + izmir',.13)
        v.key('tab',.24);v.key('down',.21)
        v.key('tab',.24);v.key('spc',.25)
        v.key('tab',.28);v.clean_shot('complete')
        v.key('ret',.3);v.wait('reviewing GET',5)
        v.clean_shot('review')
        v.key('ret',.2);v.key('ctrl-t',.5);v.key('ctrl-w',.45)
        v.key('esc',.25)
        assert srv.paths==['/'] and not other.paths
        mark=len(v.read())
        v.key('ret',.31);v.wait('reviewing GET',6,mark)
        v.key('ctrl-ret',.5);v.wait('Reader:',10,mark)
        v.clean_shot('result')
        query={'lang':'tr&az','q':'çeşme + izmir','yer':'ege','notlar':'on','bul':'evet'}
        assert srv.paths==['/','/ara?'+urllib.parse.urlencode(query)] and not other.paths,srv.paths
        mark=len(v.read());v.key('alt-left',.55)
        v.wait('Reader:',10,mark);v.key('shift-tab',.35);v.key('ret',.45)
        assert srv.paths[-2:]==['/','/more'] and not other.paths,srv.paths
        assert all(x not in v.read() for x in ('PANIC','SECRET','%C3%A7','%C3%87'))
        print('PASS GET review, required field, accented text, choices, escaping, cancel, tabs, back, skipped blocked fields')
if __name__=='__main__':run()
