"""Change IP configuration on an emulated LAN and test two cold boots."""
from interact import Desk
from net import serve
from machine import WORK
from install import run
import sys,os,shutil

def page(v):
    v.key('meta_l-i',.54);v.wait('Window open: Ayarlar',7)
    v.key('8',.44)

def main():
    base=WORK/'ethernet-install.raw'
    if '--reuse' not in sys.argv:run('sata',192,'ethernet')
    path=WORK/'static.raw'
    shutil.copyfile(base,path)
    opts=dict(source=None,chipset='q35',disk=path,net=True,extra=[
        '-netdev','user,id=n0','-device',os.environ.get('NIC','e1000')+',netdev=n0,id=lan'])
    with Desk('ethernet-config',**opts) as v:
        v.ready();v.wait('Network: DHCP 10.0.2.15',14)
        page(v);v.clean_shot('dhcp')
        v.key('right',.32);v.text('10.0.2.255');v.key('ret',.45)
        v.wait('Ethernet: invalid configuration',5)
        assert 'PruvaFS: saved' not in v.read()
        v.clean_shot('validation')
        v.key('ctrl-a',.25)
        v.text('10.0.2.42')
        for value in ('255.255.255.0','10.0.2.2','10.0.2.3'):
            v.key('tab',.2);v.text(value)
        v.key('ret',.4)
        v.wait('Network: manual 10.0.2.42 / gateway 10.0.2.2 / DNS 10.0.2.3',10)
        v.wait('PruvaFS: saved generation=3',10)
        v.clean_shot('manual')
        print(v.read()[-450:],flush=True)
    with serve() as server,Desk('ethernet-manual',**opts) as v:
        v.ready();v.wait('Network: manual 10.0.2.42',6)
        assert 'Network: DHCP' not in v.read()
        v.launch('pus')
        v.text(f'http://10.0.2.2:{server.server_port}\n',.12)
        v.wait('Reader:',16)
        assert server.paths==['/','/metin']
        v.key('alt-f4',.44);page(v)
        v.key('right',.3);v.key('ret',.4)
        v.wait('Network: disabled',6)
        v.wait('PruvaFS: saved generation=4',8)
        v.clean_shot('disabled')
    with Desk('ethernet-off',**opts) as v:
        v.ready();v.wait('Network: disabled',5)
        assert 'Network: DHCP' not in v.read() and 'Network: manual' not in v.read()
        page(v)
        v.key('right',.3);v.key('ret',.4)
        v.wait('Network: DHCP 10.0.2.15',12)
        v.wait('PruvaFS: saved generation=5',8)
        v.call('set_link',name='lan',up=False)
        v.wait('Network: disconnected',4)
        before=len(v.read())
        v.call('set_link',name='lan',up=True)
        v.wait('Network: DHCP 10.0.2.15',15,before)
        v.clean_shot('reconnect')
        print(v.read()[-460:],flush=True)
        assert 'PANIC' not in v.read()
    print('PASS IP validation, manual IPv4, request, offline persistence, DHCP and link reconnection')
if __name__=='__main__':main()
