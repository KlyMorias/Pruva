"""Exercise shell and GUI interoperability entirely through QMP keyboard input."""
from interact import Desk
from machine import WORK
from exchange import SHARE
from install import run
import hashlib,sys,subprocess,shutil

def test(reuse=False):
    base=WORK/'sata-install.raw' if reuse else run('sata')
    disk=WORK/'cmd-install.raw'
    shutil.copyfile(base,disk)
    with Desk('commands',source=None,chipset='q35',disk=disk) as v:
        v.ready();v.key('meta_l-t',.5)
        v.wait('Window open: Terminal',6)
        v.text('mkdir Ada\nmkdir Yelken\nyaz ilk.txt Deniz\ncp ilk.txt Ada\n',.105)
        v.wait('Files: copy count=1 target=9',5)
        v.text('mv Ada/ilk.txt Yelken\ncd Yelken\nren ilk.txt yeni.txt\nstat yeni.txt\nsha256 yeni.txt\n',.1)
        v.wait('Files: move count=1 target=10',5)
        v.wait('Terminal: SHA256 complete file=12',6)
        v.clean_shot('digest')
        v.text('yaz kayit.txt ',.105);v.key('ctrl-v',.25);v.key('ret',.35)
        v.text('aktar kayit.txt\n',.1)
        v.wait('Window open: Aktarım arg=13',5)
        v.key('ret',.45);v.key('ret',.45)
        v.wait('Exchange: exported PRV00001.TXT',6)
        assert 'PANIC' not in v.read()
    digest=subprocess.check_output(['mtype','-i',f'{disk}@@{SHARE}','::/PRV00001.TXT']).decode()
    assert digest==hashlib.sha256(b'Deniz').hexdigest(),digest
    print('PASS Terminal paths, directory creation, write, cp, mv, rename, stat, sha256, clipboard and FAT export')
if __name__=='__main__':test('--reuse' in sys.argv)
