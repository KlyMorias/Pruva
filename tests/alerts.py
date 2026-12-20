"""Clock deadlines without a window, private alerts and saved agenda."""
from interact import Desk
from install import run
from machine import WORK
import shutil,sys,time

def test(reuse=False):
    if not reuse:run('sata',192,'alarm',['shift-p','r','u','v','a'])
    disk=WORK/'alerts-test.raw'
    shutil.copyfile(WORK/'alarm-install.raw',disk)
    rtc='base=2026-12-19T09:10:00,clock=vm'
    with Desk('alerts',source=None,disk=disk,chipset='q35',rtc=rtc) as v:
        v.ready()
        v.launch('takv')
        v.wait('Window open: Takvim',5)
        v.key('ret',.3);v.text('12:10 Rapor');v.key('ret',.55)
        v.wait('Calendar: saved id=0 scheduled=1',6)
        v.wait('Calendar: fired id=0',6)
        v.key('ctrl-n',.34);v.text('18:30 Akşam');v.key('ret',.53)
        v.wait('Calendar: saved id=1 scheduled=1',5)
        v.key('ctrl-ret',.34);v.text('Liste');v.key('ret',.45)
        v.wait('Calendar: saved id=2 scheduled=0',5)
        v.clean_shot('agenda')
        v.key('delete',.4);v.key('ret',.46)
        v.wait('Calendar: removed id=2',7)
        v.key('alt-f4',.41)
        v.key('meta_l-b',.5)
        v.wait('Alerts: showing=1 quiet=0',6)
        v.key('spc',.4);v.wait('Alerts: quiet=1',6)
        v.key('ret',.42)
        v.wait('Window open: Takvim arg=20261219',6)
        v.key('alt-f4',.46)
        v.launch('saat')
        v.key('3',.3);v.key('t',.32);v.key('spc',.45)
        v.wait('Timer: running=1',5)
        v.key('alt-f4',.54)
        v.wait('Window closed: Saat',5)
        v.key('meta_l-l',.56)
        v.wait('Timer: elapsed',16)
        v.clean_shot('locked')
        v.key('ret',.6)
        v.key('meta_l-b',.53)
        v.wait('Alerts: showing=2 quiet=1',6)
        v.clean_shot('history')
        v.key('delete',.38);v.wait('Alerts: remaining=1',5)
        v.key('ctrl-delete',.38);v.wait('Alerts: cleared',5)
        v.key('esc',.46)
        assert v.read().count('Calendar: fired id=0')==1
        assert 'Rapor' not in v.read()
        v.key('alt-f4',.5);v.key('ret',.55)
        v.proc.wait(12)
    with Desk('alerts-reboot',source=None,disk=disk,chipset='q35',rtc='base=2026-12-19T15:30:00,clock=vm') as v:
        v.ready();v.wait('Calendar: fired id=1',6)
        v.key('meta_l-b',.4);v.wait('Alerts: showing=1 quiet=1',6)
        v.clean_shot('restored')
        v.key('ret',.46);v.wait('Window open: Takvim arg=20261219',7)
        assert 'id=0' not in v.read().split('graphics ready')[-1]
    print('PASS multiple reminders, alarm without window, warm lock, clear, cold boot and quiet mode')
if __name__=='__main__':test('--reuse' in sys.argv)
