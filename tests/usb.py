from machine import VM
from concurrent.futures import ThreadPoolExecutor

def test(absolute):
    mouse='usb-tablet' if absolute else 'usb-mouse'
    opts=['-device','usb-kbd,bus=xhci.0','-device',mouse+',bus=xhci.0']
    if absolute:opts[0:0]=['-device','qemu-xhci,id=xhci']
    else:opts[0:0]=['-device','qemu-xhci,id=xhci','-drive',f'if=none,id=stick,file=out/Pruva.img,format=raw,snapshot=on','-device','usb-storage,drive=stick,bus=xhci.0,bootindex=1']
    with VM(mouse,efi=True,source='iso' if absolute else None,extra=opts,chipset='q35') as v:
        v.wait('graphics ready',50)
        print(mouse,v.read()[-1000:],v.hmp('info mice'),flush=True)
        v.key('ret',.45)
        v.shot('desktop')
        v.key('meta_l-n',.45)
        if absolute:
            v.call('input-send-event',events=[{'type':'abs','data':{'axis':'x','value':4500}},{'type':'abs','data':{'axis':'y','value':17300}}])
        else:v.hmp('mouse_move 95 28')
        v.shot('input',.5)
        print(v.read()[-180:],flush=True)
        assert 'Window open: Notlar' in v.read()
        assert 'kind=1' in v.read()
        assert ('kind=3' if absolute else 'kind=2') in v.read()
if __name__=='__main__':
    with ThreadPoolExecutor(2) as p:list(p.map(test,[True,False]))
