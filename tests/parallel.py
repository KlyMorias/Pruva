"""Identical guest framebuffer contents on one and several processors."""
from PIL import Image, ImageChops
from concurrent.futures import ThreadPoolExecutor
from interact import Desk
from machine import WORK

VIEWS=('welcome','files','scaled','large','overlap','settings')
def guest(cores,efi=False):
    with Desk('draw-'+str(cores),efi=efi,chipset='q35',extra=['-smp',str(cores)],
              rtc='base=2026-01-25T12:00:06,clock=vm') as v:
        v.ready()
        if cores>1:
            assert 'SMP: online='+str(min(cores,8))+' ' in v.read(),v.read()[-1200:]
        v.clean_shot('welcome')
        v.key('ret',.6);v.key('meta_l-e',.65)
        v.wait('Window open: Dosyalar',6)
        v.clean_shot('files')
        for percent,label in ((125,'scaled'),(150,'large')):
            v.key('meta_l-ctrl-equal',.6)
            v.wait(f'Display: scale={percent}',6)
            v.clean_shot(label)
        v.key('meta_l-ctrl-0',.6)
        v.wait('Display: scale=100',6)
        v.key('meta_l-i',.7);v.wait('Window open: Ayarlar',5)
        v.clean_shot('overlap')
        v.key('2',.5)
        v.clean_shot('settings')
        v.key('ctrl-shift-esc',.5);v.key('3',.4);v.clean_shot('hardware')
        v.key('alt-f4',.5);v.key('meta_l-d',.7)
        v.key('alt-f4',.6);v.key('ret',.4);v.proc.wait(16)
        assert 'PANIC' not in v.read() and 'S5 requested' in v.read()
        print('PASS boot, scaled rendering and S5',cores,flush=True)
def run():
    with ThreadPoolExecutor(2) as pool:list(pool.map(guest,(1,4)))
    for name in VIEWS:
        a,b=(Image.open(WORK/f'draw-{count}'/(name+'.png')).convert('RGB') for count in (1,4))
        box=ImageChops.difference(a,b).getbbox()
        assert box is None,(name,box)
        print('PASS pixel identity',name,a.size,flush=True)
if __name__=='__main__':run()
