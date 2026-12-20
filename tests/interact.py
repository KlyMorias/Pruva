"""Hardware-level input helpers for QEMU's xHCI HID devices."""
from machine import VM
from PIL import Image
import time

USB=['-device','qemu-xhci,id=xhci','-device','usb-kbd,bus=xhci.0','-device','usb-tablet,bus=xhci.0']
class Desk(VM):
    def __init__(self,name='desktop',*,extra=(),**kw):
        super().__init__(name,extra=[*USB,*extra],**kw)
    def ready(self):
        self.wait('graphics ready',50)
        im=Image.open(self.shot('boot'))
        self.w,self.h=im.size
        self.move(self.w-12,self.h-20)
        im.close()
    def move(self,x,y,delay=.13):
        self.call('input-send-event',events=[{'type':'abs','data':{'axis':axis,'value':min(32767,round((v+.45)*32768/dim))}} for axis,v,dim in [('x',x,self.w),('y',y,self.h)]])
        time.sleep(delay)
    def button(self,down,button='left',delay=.14):
        self.call('input-send-event',events=[{'type':'btn','data':{'button':button,'down':down}}])
        time.sleep(delay)
    def click(self,x,y,button='left',delay=.26):
        self.move(x,y)
        self.button(True,button)
        self.button(False,button,delay)
    def drag(self,x,y,tx,ty):
        self.move(x,y)
        self.button(True)
        for i in range(1,7):self.move(x+(tx-x)*i/6,y+(ty-y)*i/6)
        self.button(False,delay=.35)
    def text(self,s,delay=.105):
        turkish={'ş':'semicolon','ı':'i','i':'apostrophe','ğ':'bracket_left','ü':'bracket_right','ö':'comma','ç':'dot',' ':'spc',
                 '.':'slash',',':'backslash',':':'shift-slash','/':'shift-7','+':'shift-4','-':'equal','*':'minus','=':'shift-0','\n':'ret'}
        for ch in s:
            # Capital dotted I lowercases to two Unicode scalars by default.
            # Map both uppercase Turkish letters to their physical keys.
            lower={'İ':'i','I':'ı'}.get(ch,ch.lower())
            k=turkish.get(lower,lower)
            if ch.isupper():k='shift-'+k
            self.key(k,delay)
    def launch(self,query):
        self.key('ctrl-spc',.4)
        self.text(query)
        self.key('ret',.55)
    def clean_shot(self,name):
        self.move(self.w-10,self.h-12,.55)
        self.shot(name)

if __name__=='__main__':
    with Desk('interactive') as v:
        v.ready()
        v.click(461,485)
        v.wait('DESKTOP live',6)
        v.click(987,841)
        v.wait('Window open: Ayarlar',6)
        v.clean_shot('looks')
        for i in [2,3,4,5,6,7]:
            v.key(str(i),.4);v.shot('pref'+str(i))
        v.key('1')
        v.key('spc',.72)
        v.shot('night')
        v.key('alt-f4',.4)
        v.launch('takv')
        v.key('ret')
        v.text('Hedef')
        v.key('ret',.5)
        v.shot('calendar')
        v.launch('hesap')
        v.text('18+24\n')
        v.shot('calc',.6)
        v.launch('saat')
        v.key('2');v.key('spc',.7);v.shot('watch')
        print(v.read()[-850:])
        assert 'Calculator: result 42' in v.read()
