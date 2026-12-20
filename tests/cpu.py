from machine import VM, OUT
from concurrent.futures import ThreadPoolExecutor
def test(efi):
    with VM('user-'+('uefi' if efi else 'bios'),efi=efi,source='img',image=OUT/'cases'/'CPU.img',debug=True,mem=256) as v:
        v.wait('CPU-TEST PASS',35)
        assert 'PAGE-TEST PASS' in v.read() and 'Paging: WP=1 NX=1' in v.read()
        v.wait('graphics ready')
        assert 'STORE-TEST PASS' in v.read() and 'FRAME-TEST PASS' in v.read()
        assert 'OOM-TEST PASS' in v.read() and 'MEMORY-TEST PASS' in v.read()
        v.key('ret',.5);v.key('meta_l-e',.5)
        v.wait('Window open: Dosyalar',8)
        print(v.read()[-560:])
if __name__=='__main__':
    with ThreadPoolExecutor(2) as pool:list(pool.map(test,[False,True]))
