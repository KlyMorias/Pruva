#include "agenda.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
static AgendaImport imported;
static Reminder events[MAX_EVENTS];
static u8 rules[MAX_EVENTS];
static char text[ICAL_OUTPUT],second[ICAL_OUTPUT];
static Date stamp={2026,12,20,9,55,50};
static void dates(void){
    Reminder r={2024,1,31,"00:10 Kıyı"};
    for(int i=0;i<PERIODS;i++){
        assert(!agenda_match(&r,i,2024,1,30));
        assert(agenda_match(&r,i,2024,1,31));
    }
    assert(!agenda_match(&r,MONTHLY,2024,2,29));
    assert(!agenda_match(&r,MONTHLY,2024,2,31));
    assert(agenda_match(&r,MONTHLY,2024,3,31));
    assert(agenda_match(&r,BIWEEKLY,2024,2,14)&&!agenda_match(&r,BIWEEKLY,2024,2,7));
    assert(agenda_match(&r,WEEKLY,2024,2,7)&&!agenda_match(&r,WEEKLY,2024,2,8));
    r=(Reminder){2024,2,29,"00:10 Vapur"};
    assert(agenda_match(&r,YEARLY,2028,2,29)&&!agenda_match(&r,YEARLY,2025,2,28));
    Date date={2028,2,28,23,55,19},target;
    assert(agenda_alert(&r,event_style(YEARLY,FIFTEEN,0),date,0,&target));
    assert(target.day==29&&target.hour==0&&target.minute==10);
    assert(!agenda_alert(&r,event_style(YEARLY,FIFTEEN,0),shift_date(date,1),0,&target));
    assert(agenda_alert(&r,event_style(YEARLY,FIFTEEN,0),shift_date(date,3),3,&target));
    assert(!agenda_alert(&r,event_style(YEARLY,SILENT,0),target,0,&date));
    assert(agenda_alert(&r,event_style(YEARLY,ONE_DAY,0),shift_date(target,-1440),0,&date));
    date=(Date){.year=1900,.month=1,.day=1};
    while(date.year<2200){
        Date next=shift_date(date,1440);
        assert(agenda_number(next.year,next.month,next.day)==agenda_number(date.year,date.month,date.day)+1);
        assert((day_of_week(date.year,date.month,date.day)+1)%7==day_of_week(next.year,next.month,next.day));
        date=next;
    }
}
static int parse(const char *s){return ical_parse((const u8*)s,strlen(s),180,&imported);}
static void roundtrip(void){
    for(int i=0;i<MAX_EVENTS;i++){
        events[i]=(Reminder){.year=2026,.month=12,.day=(i%28)+1};
        FMT(events[i].text,"%02d:%02d Güneşin doğuşu, çağrı; Şişli\\. Şişli Şişli Şişli Şişli Şişli Şişli %d",i%24,i%60,i);
        rules[i]=event_style(i%8,(i/8)%8,i%4);
    }
    events[0]=(Reminder){2026,1,1,"Yılbaşı"};
    int n=ical_write(events,rules,-1,stamp,text,sizeof text);
    assert(n>10000&&parse(text)==ICAL_OK&&imported.count==MAX_EVENTS&&!imported.skipped);
    assert(!memcmp(rules,imported.rules,sizeof rules));
    for(int i=0;i<MAX_EVENTS;i++){
        assert(!strcmp(events[i].text,imported.events[i].text));
        assert(imported.events[i].day==events[i].day);
    }
    assert(!ical_write(events,rules,-1,stamp,second,n));
    assert(ical_write(events,rules,-1,stamp,second,n+1)==n&&!strcmp(second,text));
    FILE *file=fopen("result.ics","wb");assert(file&&fwrite(text,1,n,file)==(u32)n&&!fclose(file));
    assert(ical_write(events,rules,10,stamp,second,sizeof second)>0);
    assert(parse(second)==ICAL_OK&&imported.count==1);
}
static void files(void){
    FILE *f=fopen("sample.ics","rb");assert(f);
    int n=fread(second,1,sizeof second,f);assert(n>0&&n<COUNT(second)&&!fclose(f));
    second[n]=0;
    assert(parse(second)==ICAL_OK);
    assert(imported.count==9&&imported.skipped==2&&imported.duplicates==1);
    assert(!strcmp(imported.events[0].text,"00:10 İstanbul, Ankara; İzmir")&&imported.events[0].day==20);
    assert(imported.rules[0]==event_style(WEEKLY,FIFTEEN,0));
    assert(!strcmp(imported.events[1].text,"Tatil"));
    assert(imported.events[2].day==31&&imported.events[3].month==3&&imported.events[4].month==5);
    assert(imported.events[5].day==31&&imported.events[6].day==1&&imported.events[7].day==2);
    assert(!strcmp(imported.events[8].text,"09:30 Toplantı"));
    for(int i=0;i<6000;i++){
        int size=1+rand()%n,off=rand()%size;
        char old=second[off];second[off]=rand();
        int status=ical_parse((const u8*)second,i%3==0?n:size,180,&imported);
        if(status)assert(!imported.count);
        else assert(imported.count>=0&&imported.count<=MAX_EVENTS);
        second[off]=old;
    }
}
#define DOC(part) "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VEVENT\r\n" part "\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n"
static void malformed(void){
    assert(parse("BEGIN:VCALENDAR\nBEGIN:VEVENT\nSUMMARY:test\n")==ICAL_INVALID);
    assert(parse(DOC("DTSTART:20260229\nSUMMARY:A"))==ICAL_OK&&imported.skipped==1);
    assert(parse(DOC("DTSTART:20260301\nSUMMARY:A\nRRULE:FREQ=YEARLY;COUNT=65"))==ICAL_FULL&&!imported.count);
    assert(parse(DOC("DTSTART:20260301\nSUMMARY:A\nRRULE:FREQ=MONTHLY;BYDAY=-2MO"))==ICAL_OK&&imported.skipped);
    assert(parse(DOC("DTSTART:20260301\nSUMMARY:A\nEND:VTIMEZONE"))==ICAL_INVALID);
    assert(parse(DOC("DTSTART:20260301\nSUMMARY:A\nEXDATE:20260301"))==ICAL_OK&&imported.skipped);
    assert(parse(DOC("DTSTART:20260301\nSUMMARY:A\nSTATUS:CANCELLED"))==ICAL_OK&&imported.skipped);
    assert(parse(DOC("DTSTART:20260301T091000Z\nSUMMARY:Düzenleme\nRRULE:FREQ=DAILY;COUNT=1"))==ICAL_OK&&imported.count==1);
    assert(parse(DOC("SUMMARY:Çağrı\nDTSTART:20260301T091000Z\nSUMMARY:Kopya"))==ICAL_OK&&imported.skipped);
    assert(parse(DOC("DTSTART:20260301T091000Z\nSUMMARY:İz\n mir\\; \xc3\n \xa7" "ay"))==ICAL_OK);
    assert(!strcmp(imported.events[0].text,"12:10 İzmir; çay"));
    assert(ical_parse(NULL,0,0,NULL)==ICAL_INVALID);
}
int main(void){
    dates();roundtrip();files();malformed();
    puts("PASS 300-year date grid, leap years, recurrence, alerts, bounded ICS import and 64-slot round-trip");
}
