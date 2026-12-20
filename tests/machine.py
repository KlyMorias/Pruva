"""Boot the actual media and send real QEMU keyboard/mouse events over QMP."""
import contextlib, json, os, pathlib, shutil, socket, subprocess, sys, time

ROOT = pathlib.Path(__file__).resolve().parents[1]
WORK = ROOT / ".work"
OUT = ROOT / "out"

class VM:
    def __init__(self, name='pruva', efi=False, source='iso', disk=None, chipset='pc',
                 extra=(), mem=512, net=False, debug=False, image=None, cpu='max', rtc='base=utc,clock=host'):
        self.dir=WORK / name
        self.dir.mkdir(parents=True,exist_ok=True)
        self.sockpath=str(self.dir/'qmp')
        self.log=self.dir/'serial.log'
        self.err=self.dir/'qemu.log'
        cmd=['qemu-system-x86_64','-machine',chipset,'-cpu',cpu,'-accel','tcg','-m',str(mem),
             '-display','none','-no-reboot','-serial','file:'+str(self.log),
             '-qmp','unix:'+self.sockpath+',server=on,wait=off','-vga','std',
             '-rtc',rtc]
        if os.environ.get('PRDATA'):cmd+=['-L',os.environ['PRDATA']]
        if not net:cmd+=['-nic','none']
        if debug:cmd+=['-d','int,cpu_reset','-D',str(self.dir/'debug.txt')]
        if efi:
            base=pathlib.Path(os.environ.get('OVMF','/usr/share/OVMF'))
            vars=self.dir/'vars.fd'
            shutil.copyfile(base/'OVMF_VARS_4M.fd',vars)
            cmd+=['-drive',f'if=pflash,format=raw,unit=0,file={base}/OVMF_CODE_4M.fd,readonly=on',
                  '-drive',f'if=pflash,format=raw,unit=1,file={vars}']
        if source=='iso':
            cmd+=['-cdrom',str(image or OUT/'Pruva.iso'),'-boot','order=d']
        elif source=='img':
            cmd+=['-drive',f'file={image or OUT/"Pruva.img"},format=raw,snapshot=on,if=ide,index=0','-boot','order=c']
        elif source=='usb':
            cmd+=['-device','qemu-xhci','-drive',f'file={image or OUT/"Pruva.img"},format=raw,snapshot=on,if=none,id=stick',
                  '-device','usb-storage,drive=stick,bootindex=1']
        if disk:
            assert pathlib.Path(disk).is_file(), "VM disks must be files"
            cmd+=['-drive',f'file={disk},format=raw,if=ide,index=0']
        cmd+=list(extra)
        self.cmd=cmd
        self.proc=None

    def __enter__(self):
        self.log.write_text('')
        with self.err.open('wb') as err:
            self.proc=subprocess.Popen(self.cmd,stdout=err,stderr=err)
        try:
            self.sock=socket.socket(socket.AF_UNIX)
            self.sock.settimeout(12)
            end=time.time()+10
            while time.time()<end:
                if self.proc.poll() is not None: raise RuntimeError(self.err.read_text())
                try:
                    self.sock.connect(self.sockpath)
                    break
                except (FileNotFoundError,ConnectionRefusedError):
                    time.sleep(.03)
            self.rw=self.sock.makefile('rwb',buffering=0)
            assert 'QMP' in self._read()
            self.call('qmp_capabilities')
            return self
        except Exception:
            self.stop()
            raise

    def _read(self):
        return json.loads(self.rw.readline())

    def call(self,cmd,**kwargs):
        self.rw.write(json.dumps({'execute':cmd,'arguments':kwargs}).encode()+b'\n')
        while True:
            r=self._read()
            if 'error' in r:raise RuntimeError(r['error'])
            if 'return' in r:return r['return']

    def hmp(self,cmd):
        return self.call('human-monitor-command',**{'command-line':cmd})

    def read(self):
        return self.log.read_text(errors='replace')

    def wait(self,token,timeout=30,since=0):
        deadline=time.monotonic()+timeout
        while time.monotonic()<deadline:
            log=self.read()[since:]
            if token in log:return log
            if 'PANIC' in log or self.proc.poll() is not None:break
            time.sleep(.05)
        if self.proc.poll() is None:
            self.shot('timeout')
            (self.dir/'registers.txt').write_text(self.hmp('info registers'))
        raise RuntimeError(f'{self.dir.name} waiting for {token}: '+self.read()[-1500:]+'\n'+self.err.read_text()[-700:])

    def shot(self,name='screen',delay=0):
        if delay:time.sleep(delay)
        path=self.dir/(name+'.png')
        self.call('screendump',filename=str(path),format='png')
        return path

    def key(self,keys,delay=.12):
        reply=self.hmp('sendkey '+keys+' 40')
        if reply.strip():raise RuntimeError(f'sendkey {keys!r}: {reply}')
        if delay:time.sleep(delay)

    def stop(self):
        if self.proc is not None:
            with contextlib.suppress(Exception):self.call('quit')
            try:self.proc.wait(2)
            except subprocess.TimeoutExpired:self.proc.kill();self.proc.wait()
        with contextlib.suppress(Exception):self.rw.close()
        with contextlib.suppress(Exception):self.sock.close()

    def __exit__(self,*args):self.stop()

def test_boot(opts):
    efi,source=opts
    name=('uefi' if efi else 'bios')+'-'+source
    with VM(name,efi,source) as vm:
        vm.wait('graphics ready',20)
        print(name,vm.read()[-240:],vm.shot(),flush=True)

if __name__=='__main__':
    from concurrent.futures import ThreadPoolExecutor
    with ThreadPoolExecutor(3) as pool:
        list(pool.map(test_boot,[(e,s) for e in [False,True] for s in ['iso','img']]))
