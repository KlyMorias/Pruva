from machine import VM, WORK
from concurrent.futures import ThreadPoolExecutor

def run(bus):
    WORK.mkdir(exist_ok=True)
    path=WORK/(bus+'.raw')
    with open(path,'wb') as f:f.truncate(128<<20)
    args=dict(chipset='pc' if bus=='ide' else 'q35',efi=bus!='ide')
    if bus=='nvme':
        args['extra']=['-drive',f'file={path},format=raw,if=none,id=nvtest','-device','nvme,drive=nvtest,serial=PRUVATEST']
    else:args['disk']=path
    with VM('probe-'+bus,**args) as v:
        v.wait('graphics ready',40)
        print(bus,v.read()[-660:],flush=True)
        assert 'blank header=1' in v.read()
if __name__=='__main__':
    with ThreadPoolExecutor(3) as pool:list(pool.map(run,['ide','sata','nvme']))
