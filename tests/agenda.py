"""Generate iCalendar with an independent RFC 5545 implementation."""
from datetime import date,datetime,timezone,timedelta
from pathlib import Path
import subprocess
from icalendar import Calendar,Event,Alarm
from machine import OUT,WORK

ROOT=WORK/'agenda'


def fixture():
    ROOT.mkdir(parents=True,exist_ok=True)
    cal=Calendar()
    cal.add('prodid','-//Kıyı//TR')
    cal.add('version','2.0')

    def add(title,start,rule=None,notice=None):
        entry=Event()
        entry.add('uid',f'{len(cal.subcomponents)}@local.invalid')
        entry.add('dtstamp',datetime(2026,12,19,tzinfo=timezone.utc))
        entry.add('summary',title)
        entry.add('dtstart',start)
        if rule:entry.add('rrule',rule)
        if notice:
            alarm=Alarm();alarm.add('action','DISPLAY');alarm.add('description','İskele')
            alarm.add('trigger',-timedelta(minutes=notice));entry.add_component(alarm)
        cal.add_component(entry)
        return entry

    for _ in range(2):
        add('İstanbul, Ankara; İzmir',datetime(2026,12,19,21,10,tzinfo=timezone.utc),dict(freq='WEEKLY'),15)
    add('Tatil',date(2027,1,1))
    add('Ay sonu',date(2027,1,31),dict(freq='MONTHLY',count=3))
    add('Dönem',date(2026,12,31),dict(freq='DAILY',until=date(2027,1,2)))
    add('Toplantı',datetime(2026,12,20,9,30),dict(freq='WEEKLY',byday=['MO','TU','WE','TH','FR']))
    add('İptal edilen',date(2026,12,23)).add('status','CANCELLED')
    add('Yerel',datetime(2026,12,21,10,11)).get('dtstart').params['TZID']='America/New_York'
    path=ROOT/'sample.ics'
    path.write_bytes(cal.to_ical())
    return path


def verify():
    raw=(ROOT/'result.ics').read_bytes()
    assert raw.endswith(b'\r\n') and b'\r\n ' in raw
    for line in raw.split(b'\r\n'):
        assert len(line)<=75
        line.decode('utf-8')
    cal=Calendar.from_ical(raw)
    events=cal.walk('VEVENT')
    assert len(events)==64 and len(set(e['uid'] for e in events))==64
    assert events[0].decoded('dtstart')==date(2026,1,1) and str(events[0]['summary'])=='Yılbaşı'
    assert str(events[1]['summary']).startswith('Güneşin doğuşu, çağrı; Şişli\\.')
    assert events[2]['rrule']['BYDAY']==['MO','TU','WE','TH','FR']
    assert events[4]['rrule']['INTERVAL']==[2]
    assert events[24].walk('VALARM')[0].decoded('trigger')==-timedelta(minutes=15)
    assert not events[-1].walk('VALARM')
    print('PASS icalendar external reader, CRLF folding, Unicode, escapes, repeats, display alarms')


if __name__=='__main__':
    fixture()
    subprocess.run([OUT/'test-agenda'],cwd=ROOT,check=True)
    verify()
