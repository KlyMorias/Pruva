from machine import VM,WORK
from install import opts
import hashlib,time
def digest(p):
    with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
def protected(label,where):
    path=WORK/(label+'.raw')
    with path.open('wb') as f:
        f.truncate(128<<20)
        f.seek(where)
        f.write(b'Existing data must remain intact.')
    before=digest(path)
    with VM('protect-'+label,**opts('sata',path)) as v:
        v.wait('graphics ready',40)
        v.key('f2',.45)
        v.wait('SETUP disk selection')
        v.key('down',.35)
        v.shot('selection',.25)
        v.key('ret',.35)
        if where==0:
            assert 'SETUP step=1' not in v.read() and 'INSTALL' not in v.read()
        else:
            v.wait('SETUP step=1')
            v.key('ret',.3)
            v.wait('SETUP step=2')
            v.key('spc',.3)
            v.key('ret')
            v.wait('INSTALL stopped:',80)
            assert 'INSTALL verified' not in v.read()
            v.shot('stopped',.45)
    after=digest(path)
    assert before==after
    print('PASS',label,'unchanged SHA256',after,flush=True)
if __name__=='__main__':
    WORK.mkdir(exist_ok=True)
    protected('partition',0)
    protected('middle',82<<20)
