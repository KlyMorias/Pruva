"""Import iCalendar via real USB, confirm, schedule across midnight,
export and verify repeated events after a cold EFI reboot."""
from datetime import timedelta
import shutil
import sys

from icalendar import Calendar
from agenda import fixture
from exchange import digest
from install import run
from interact import Desk
from machine import WORK
from picker import save
from workbook import device,export,read


def calendar(master):
    path=fixture()
    card,options=device('agenda-usb',path,'Günler.ics')
    original=digest(card)
    disk=WORK/'agenda-run.raw'
    shutil.copyfile(master,disk)
    with Desk('agenda-desk',source=None,chipset='q35',disk=disk,mem=256,
              rtc='base=2026-12-19T20:55:00,clock=vm',extra=options) as v:
        v.ready()
        v.launch('aktar');v.wait('Exchange: FAT16 source=0 entries=1',8)
        v.key('ret',.87)
        v.wait('Exchange: imported type=15',8)
        v.click(901,661)
        v.wait('Calendar: preview add=9 duplicates=1 skipped=2',8)
        v.clean_shot('import')
        v.key('esc',.34)
        assert 'Calendar: imported' not in v.read()
        v.launch('günler.ics')
        v.key('ret',.48)
        v.wait('Calendar: imported=9',7)
        v.wait('Calendar: fired id=0 date=20261220',8)
        v.key('meta_l-b',.55)
        v.clean_shot('midnight')
        v.key('ret',.55)
        v.wait('Window open: Takvim arg=20261220',8)
        v.clean_shot('december')
        v.key('ctrl-n',.45)
        v.text('14:30 İmbat',.16)
        for key in ['tab','5','tab','6','tab','3']:v.key(key,.21)
        v.clean_shot('compose')
        v.key('ret',.7)
        v.wait('Calendar: saved id=9 scheduled=1 repeat=4 lead=5',8)
        v.clean_shot('ready')
        save(v,'İmbat.ics',15)
        export(v,'00001.ICS')
        v.launch('günler.ics')
        v.wait('Calendar: preview add=0 duplicates=10 skipped=2',10)
        v.clean_shot('duplicate')
        assert v.read().count('Calendar: fired id=0')==1
        assert 'İmbat' not in v.read()
    assert digest(card)==original
    raw=read(disk,'PRV00001.ICS').getvalue()
    (WORK/'agenda-desk'/'Takvim.ics').write_bytes(raw)
    entries=Calendar.from_ical(raw).walk('VEVENT')
    assert len(entries)==10
    current=next(e for e in entries if str(e['summary'])=='İmbat')
    assert current['rrule']['INTERVAL']==[2] and current['rrule']['FREQ']==['WEEKLY']
    assert current.walk('VALARM')[0].decoded('trigger')==-timedelta(hours=1)
    assert str(current.get('x-pruva-color'))=='2'
    print('PASS cancelled/confirmed ICS import, midnight alarm, selected export, duplicate preview and independent ICS validation',flush=True)
    with Desk('agenda-cold',source=None,disk=disk,chipset='q35',efi=True,
              rtc='base=2027-01-03T10:30:00,clock=vm') as v:
        v.ready()
        v.wait('Calendar: fired id=9 date=20270103',9)
        v.key('meta_l-b',.51);v.key('ret',.55)
        v.wait('Window open: Takvim arg=20270103')
        v.clean_shot('january')
        v.key('end',.2);v.key('r',.4);v.key('esc',.5)
        assert v.read().count('Calendar: fired id=9')==1
    print('PASS cold EFI biweekly alert in a different year',flush=True)


if __name__=='__main__':
    calendar(WORK/'alarm-install.raw' if '--reuse' in sys.argv else run('sata',192,'caldata'))
