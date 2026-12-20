"""Verify the boot repair UI and offline image changes in an actual VM."""
from dual import *
from concurrent.futures import ThreadPoolExecutor

def approved(v,key,code):
    v.clean_shot('ready')
    v.key(key,.3)
    v.wait('Recovery: confirming action='+str(code),5)
    v.key('ret',.3)
    assert 'Service: approved' not in v.read()
    v.key('spc',.2)
    v.key('esc',.2)
    assert 'Service: approved' not in v.read()
    v.key(key,.3)
    v.key('spc',.5)
    v.shot('consent')
    v.key('ret',.15)
    v.wait('Service: approved action='+str(code),5)
    v.shot('transfer')
    v.wait('Service: complete action='+str(code),60)
    v.clean_shot('complete')

def repair(source,online,efi):
    name='repair-'+('online-' if online else 'live-')+('uefi' if efi else 'bios')
    target=WORK/(name+'.raw')
    shutil.copyfile(source,target)
    damaged=SYS if efi else BAK
    flip(target,damaged+(0 if efi else 45812))
    with Desk(name,chipset='q35',source=None if online else 'iso',efi=efi,disk=target) as v:
        v.ready()
        if online:
            assert (RECOVERED in v.read())==efi
            v.key('meta_l-i',.4);v.wait('Window open: Ayarlar')
            v.key('6',.45);v.shot('storage')
        v.key('f8')
        v.wait('Service: ready primary=%d backup=%d actions=1'%(int(not efi),int(efi)))
        approved(v,'r',1)
        v.key('ret',.5)
        v.shot('back')
    assert digest(target)==digest(source),'Disk contents after repair differ from pristine installation'
    with Desk(name+'-boot',chipset='q35',source=None,efi=not efi,disk=target) as v:
        v.ready()
        assert RECOVERED not in v.read() and 'PruvaFS: mounted' in v.read()
    target.unlink()
    print(name,'repair and cold boot from primary; entire disk digest restored: PASS',flush=True)

def variant(path,side,n):
    # A harmless old-build fixture. Change an unused padding byte at the
    # end of the embedded BIOS image and regenerate its two checksums.
    with path.open('r+b') as fp:
        fp.seek(side)
        slot=bytearray(fp.read(SIZE))
        size=struct.unpack_from('<I',slot,4)[0]
        assert slot[size-1]==0
        slot[size-1]=n
        struct.pack_into('<I',slot,72,crc(slot[512:size]))
        struct.pack_into('<I',slot,76,crc(slot[:76]))
        fp.seek(side);fp.write(slot)
    return digest(path,side,SIZE)

def update(source):
    target=WORK/'update-test.raw'
    shutil.copyfile(source,target)
    old=variant(target,SYS,1)
    other=variant(target,BAK,2)
    new=digest(source,SYS,SIZE)
    assert len({old,other,new})==3
    user=digest(source,DATA)
    front=digest(source,0,SYS)
    firmware=digest(source,BAK+SIZE,DATA-BAK-SIZE)
    for stage,key,code,flags in [('update','g',2,6),('restore','y',4,4)]:
        with Desk('recovery-'+stage,chipset='q35',disk=target) as v:
            v.ready();v.key('f8')
            v.wait('Service: ready primary=1 backup=1 actions='+str(flags))
            approved(v,key,code)
        assert digest(target,SYS,SIZE)==(new if code==2 else old)
        assert digest(target,BAK,SIZE)==old
        assert digest(target,DATA)==user
        assert digest(target,0,SYS)==front
        assert digest(target,BAK+SIZE,DATA-BAK-SIZE)==firmware
        with Desk('recovery-boot-'+stage,chipset='q35',disk=target,source=None,efi=code==2) as v:
            v.ready()
            assert RECOVERED not in v.read() and 'PruvaFS: mounted' in v.read()
        print(stage,'cold boot, both slots, loaders and all user sectors: PASS',flush=True)
    target.unlink()

if __name__=='__main__':
    src=WORK/'dual-install.raw'
    if '--reuse' not in sys.argv:run('sata',192,'dual',['shift-p','r','u','v','a'])
    with ThreadPoolExecutor(2) as pool:
        tests=[pool.submit(repair,src,online,efi) for online in [True,False] for efi in [True,False]]
        tests.append(pool.submit(update,src))
        for test in tests:test.result()
