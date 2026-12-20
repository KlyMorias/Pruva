"""Reference clock and interrupt delivery tests against emulated hardware."""
from machine import VM,OUT
from concurrent.futures import ThreadPoolExecutor
import re,sys

CASES=[
    ('default','pc',False,'max',1,'HPET','xAPIC'),
    ('modern','q35,pit=off',True,'max',4,'HPET','xAPIC'),
    ('no-hpet','q35,hpet=off',False,'max',2,'ACPI PM','xAPIC'),
    ('eight','q35',True,'max',8,'HPET','xAPIC'),
    ('no-nx','pc',False,'max,-nx',2,'HPET','xAPIC'),
    ('legacy','pc,acpi=off,hpet=off',False,'max,-apic',1,'PIT','PIT'),
]
def check(row):
    name,machine,efi,cpu,count,reference,source=row
    with VM('timer-'+name,efi=efi,source='img',image=OUT/'cases/CPU.img',mem=384,cpu=cpu,
            chipset=machine,extra=['-smp',str(count)]) as v:
        v.wait("Timer:",35)
        v.wait("CPU-TEST PASS",18)
        v.wait("graphics ready",12)
        log=v.read()
        assert 'FRAME-TEST PASS' in log and 'PANIC' not in log
        assert 'Timer: '+source in log and 'IRQ idle=1' in log,log[-1500:]
        freq,clock=re.search(r'TSC=(\d+) MHz \((.+)\)',log).groups()
        assert clock in {reference,'CPUID'} and 200<int(freq)<10000,(name,clock,freq)
        if machine.find('acpi=off')<0:
            assert f'ACPI: processors={count} ' in log and 'ACPI S5 PM=' in log
        assert f'SMP-TEST PASS: online={count} ' in log,log[-1500:]
        print('PASS',name,clock,freq,source,'processors',count,flush=True)
if __name__=='__main__':
    which=[i for i in CASES if len(sys.argv)==1 or i[0] in sys.argv]
    with ThreadPoolExecutor(2) as pool:list(pool.map(check,which))
