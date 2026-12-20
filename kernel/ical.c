/* Bounded RFC 5545 subset. Convert to reminders, never act on invitations,
 * web links, alarms with executable actions or attachments. Each file is
 * first parsed into a detached preview. Parsing cannot change the agenda. */
#include "agenda.h"
#include "input.h"

enum { LINE=1536, DEPTH=8, SERIES_WORK=100000 };
static char upper(char c){return c>='a'&&c<='z'?c-32:c;}
static bool eq(const char *a,const char *b){
    while(*a&&upper(*a)==upper(*b)){a++;b++;}
    return !*a&&!*b;
}
static bool same_date(Date a,Date b){
    return a.year==b.year&&a.month==b.month&&a.day==b.day;
}
static int digits(const char *p,int n){
    int value=0;
    if(!n||n>6)return -1;
    for(int i=0;i<n;i++){
        if(p[i]<'0'||p[i]>'9')return -1;
        value=value*10+p[i]-'0';
    }
    return value;
}
static char *split(char **p,char c){
    char *s=*p;
    if(!s)return NULL;
    char *sep=strchr(s,c);
    if(sep){*sep=0;*p=sep+1;}
    else *p=NULL;
    return s;
}
static bool summary(char *out,int capacity,const char *p){
    int n=0;
    while(*p){
        if(*p=='\\'){
            p++;
            if(*p=='n'||*p=='N'){
                if(n+1>=capacity)return false;
                out[n++]=' ';p++;continue;
            }
            if(*p!=','&&*p!=';'&&*p!='\\')return false;
        }
        const char *a=p;
        u32 c=utf8_next(&p);
        if(c==0xfffd||c<32||c==127||n+(p-a)>=capacity)return false;
        while(a<p)out[n++]=*a++;
    }
    out[n]=0;
    return n>0;
}
/* Native events use the profile's local clock. Accept floating dates,
 * UTC, and Istanbul since the end of seasonal clock changes in 2016.
 * Do not guess an offset for a location we cannot resolve. */
static bool datetime(const char *s,char *params,int timezone,Date *date,bool *timed,bool *shifted){
    int n=strlen(s);
    bool utc=n==16&&upper(s[15])=='Z';
    if(n!=8&&n!=15&&!utc)return false;
    Date d={.year=digits(s,4),.month=digits(s+4,2),.day=digits(s+6,2)};
    if(!agenda_date(d.year,d.month,d.day))return false;
    int zone=utc?0:timezone;
    bool seen_zone=false,seen_value=false;
    for(char *f;(f=split(&params,';'));){
        char *k=split(&f,'=');
        if(!f)return false;
        if(eq(k,"TZID")){
            if(seen_zone||utc||n==8)return false;
            seen_zone=true;
            if(eq(f,"UTC")||eq(f,"Etc/UTC")||eq(f,"GMT"))zone=0;
            else if((eq(f,"Europe/Istanbul")||eq(f,"Asia/Istanbul"))&&d.year>=2017)zone=180;
            else return false;
        }else if(eq(k,"VALUE")){
            if(seen_value||!eq(f,n==8?"DATE":"DATE-TIME"))return false;
            seen_value=true;
        }else return false;
    }
    if(n!=8){
        if(upper(s[8])!='T')return false;
        d.hour=digits(s+9,2);d.minute=digits(s+11,2);d.second=digits(s+13,2);
        if(d.hour<0||d.hour>23||d.minute<0||d.minute>59||d.second<0||d.second>59)return false;
    }
    *date=shift_date(d,timezone-zone);
    *shifted=timezone!=zone;*timed=n!=8;
    return agenda_date(date->year,date->month,date->day);
}
typedef struct {
    Date start,last;
    char name[96];
    int repeat,alert,color,count;
    bool got_start,timed,shifted,has_end,end_timed,rule,skip,simplified,saw_alert;
} EventInfo;
static bool rule(EventInfo *e,char *s,int zone){
    char *frequency=NULL,*days=NULL,*week=NULL;
    int step=0;
    if(e->rule)return false;
    e->rule=true;
    for(char *part;(part=split(&s,';'));){
        char *key=split(&part,'=');
        if(!part||!*part)return false;
        if(eq(key,"FREQ")&&!frequency)frequency=part;
        else if(eq(key,"INTERVAL")&&!step){
            step=digits(part,strlen(part));if(step<1||step>2)return false;
        }else if(eq(key,"COUNT")&&!e->count&&!e->has_end){
            e->count=digits(part,strlen(part));if(e->count<1)return false;
        }else if(eq(key,"UNTIL")&&!e->has_end&&!e->count){
            bool shifted;
            if(!datetime(part,NULL,zone,&e->last,&e->end_timed,&shifted))return false;
            e->has_end=true;
        }else if(eq(key,"BYDAY")&&!days)days=part;
        else if(eq(key,"WKST")&&!week)week=part;
        else return false;
    }
    if(!frequency)return false;
    if(step==2&&!eq(frequency,"WEEKLY"))return false;
    if(days){
        if(step==2||(!eq(frequency,"DAILY")&&!eq(frequency,"WEEKLY")))return false;
        if(eq(days,"MO,TU,WE,TH,FR"))e->repeat=WORKDAYS;
        else if(eq(days,"SA,SU"))e->repeat=WEEKEND;
        else{
            static const char *weekday[]={"MO","TU","WE","TH","FR","SA","SU"};
            /* A single matching BYDAY on a weekly rule is redundant. */
            if(!eq(frequency,"WEEKLY")||!e->got_start||
               !eq(days,weekday[day_of_week(e->start.year,e->start.month,e->start.day)]))return false;
            e->repeat=WEEKLY;
        }
    }else if(eq(frequency,"DAILY"))e->repeat=DAILY;
    else if(eq(frequency,"WEEKLY"))e->repeat=step==2?BIWEEKLY:WEEKLY;
    else if(eq(frequency,"MONTHLY"))e->repeat=MONTHLY;
    else if(eq(frequency,"YEARLY"))e->repeat=YEARLY;
    else return false;
    return true;
}
static void alarm(EventInfo *e,const char *s){
    static const char *times[7]={"PT0M","-PT5M","-PT10M","-PT15M","-PT30M","-PT1H","-P1D"};
    if(e->saw_alert){e->simplified=true;return;}
    e->saw_alert=true;
    for(int i=0;i<COUNT(times);i++)if(eq(s,times[i])){e->alert=i;return;}
    if(eq(s,"PT0S")||eq(s,"-PT0S")){e->alert=AT_START;return;}
    if(eq(s,"-PT60M")){e->alert=ONE_HOUR;return;}
    e->simplified=true;e->alert=SILENT;
}
static bool append(AgendaImport *out,const Reminder *r,u8 style){
    for(int i=0;i<out->count;i++){
        const Reminder *a=out->events+i;
        if(r->year==a->year&&r->month==a->month&&r->day==a->day&&
           RECURRENCE(out->rules[i])==RECURRENCE(style)&&!strcmp(r->text,a->text)){
            out->duplicates++;return true;
        }
    }
    if(out->count>=MAX_EVENTS)return false;
    out->events[out->count]=*r;out->rules[out->count++]=style;
    return true;
}
static int commit(AgendaImport *out,EventInfo *e,int *work){
    Date d=e->start;
    if(e->skip||!e->got_start||!*e->name||
       (e->rule&&e->shifted&&(e->repeat==MONTHLY||e->repeat==YEARLY||e->repeat==WORKDAYS||e->repeat==WEEKEND))||
       (!e->timed&&agenda_time(e->name)>=0)){
        out->skipped++;return ICAL_OK;
    }
    int maxname=sizeof e->name-(e->timed?6:0);
    if((int)strlen(e->name)>=maxname){out->skipped++;return ICAL_OK;}
    Reminder r={.year=d.year,.month=d.month,.day=d.day};
    if(e->timed)FMT(r.text,"%02d:%02d %s",d.hour,d.minute,e->name);
    else COPY(r.text,e->name);
    if(e->simplified||d.second||e->shifted||(!e->timed&&e->saw_alert))out->simplified++;
    u8 style=event_style(e->repeat,e->timed?e->alert:0,e->color);
    if(!e->count&&!e->has_end)return append(out,&r,style)?ICAL_OK:ICAL_FULL;
    /* Finite series are expanded into independent entries. Bound both
     * space and work, even for redundant or very sparse input series. */
    int until=agenda_number(e->last.year,e->last.month,e->last.day);
    int made=0;
    for(;;){
        if(--*work<0)return ICAL_LIMIT;
        int pos=agenda_number(d.year,d.month,d.day);
        if(e->has_end&&(pos>until||(same_date(d,e->last)&&e->end_timed&&
           d.hour*60+d.minute>e->last.hour*60+e->last.minute)))break;
        if(agenda_match(&r,style,d.year,d.month,d.day)){
            Reminder one=r;
            one.year=d.year;one.month=d.month;one.day=d.day;
            if(!append(out,&one,style&~7))return ICAL_FULL;
            if(++made==e->count)break;
        }
        d=shift_date(d,1440);
        if(d.year>2199){
            if(e->count)return ICAL_LIMIT;
            break;
        }
    }
    if(!made)out->skipped++;
    return ICAL_OK;
}
static int parse(const u8 *data,u32 bytes,int zone,AgendaImport *out){
    if(!data||!bytes||bytes>ICAL_MAX||zone< -720||zone>840)return ICAL_INVALID;
    int depth=0,work=SERIES_WORK;
    char components[DEPTH][48],line[LINE];
    bool root=false,ended=false,event=false,alarm_part=false;
    EventInfo e={0};
    u32 i=bytes>=3&&!memcmp(data,"\xef\xbb\xbf",3)?3:0;
    while(i<bytes){
        int n=0;
        bool long_line=false;
        do{
            while(i<bytes&&data[i]!='\r'&&data[i]!='\n'){
                if(data[i]<32&&data[i]!='\t')return ICAL_INVALID;
                if(n<LINE-1)line[n++]=data[i];else long_line=true;
                i++;
            }
            if(i<bytes&&data[i]=='\r')i++;
            if(i<bytes&&data[i]=='\n')i++;
            if(i>=bytes||(data[i]!=' '&&data[i]!='\t'))break;
            i++;
        }while(i<bytes);
        if(!n)continue;
        if(ended)return ICAL_INVALID;
        line[n]=0;
        char *value=line,*params=split(&value,':'),*key=split(&params,';');
        if(!value||!*key)return ICAL_INVALID;
        if(eq(key,"BEGIN")){
            if(params||depth==DEPTH||!*value||strlen(value)>=sizeof components[0])return ICAL_INVALID;
            if(!depth){
                if(!eq(value,"VCALENDAR")||root)return ICAL_INVALID;
                root=true;
            }else if(eq(value,"VEVENT")){
                if(depth!=1)return ICAL_INVALID;
                e=(EventInfo){.alert=SILENT};event=true;
            }else if(event&&depth==2&&eq(value,"VALARM"))alarm_part=true;
            COPY(components[depth],value);depth++;continue;
        }
        if(!depth)return ICAL_INVALID;
        if(eq(key,"END")){
            if(params||!eq(value,components[depth-1]))return ICAL_INVALID;
            if(event&&depth==3)alarm_part=false;
            if(event&&depth==2){
                int status=commit(out,&e,&work);
                if(status)return status;
                event=false;
            }
            if(!--depth)ended=true;
            continue;
        }
        if(depth==1){
            if(eq(key,"METHOD")&&!eq(value,"PUBLISH")&&!eq(value,"REQUEST"))return ICAL_INVALID;
            if(eq(key,"VERSION")&&!eq(value,"2.0"))return ICAL_INVALID;
        }
        if(!event||e.skip)continue;
        if(depth==3&&alarm_part){
            if(eq(key,"TRIGGER")){
                if(params&&!eq(params,"RELATED=START"))e.simplified=true;
                else alarm(&e,value);
            }
            continue;
        }
        if(depth!=2)continue;
        if(eq(key,"SUMMARY")){
            if(*e.name||long_line||!summary(e.name,sizeof e.name,value))e.skip=true;
        }else if(eq(key,"DTSTART")){
            if(e.got_start||long_line||!datetime(value,params,zone,&e.start,&e.timed,&e.shifted))e.skip=true;
            e.got_start=true;
        }else if(eq(key,"RRULE")){
            if(params||long_line||!rule(&e,value,zone))e.skip=true;
        }else if(eq(key,"RDATE")||eq(key,"EXDATE")||eq(key,"RECURRENCE-ID")||
                 eq(key,"EXRULE")||(eq(key,"STATUS")&&eq(value,"CANCELLED")))e.skip=true;
        else if(eq(key,"X-PRUVA-COLOR")){
            int color=digits(value,strlen(value));if(color>=0&&color<=3)e.color=color;
        }else if(eq(key,"DESCRIPTION")||eq(key,"LOCATION")||eq(key,"DTEND")||
                 eq(key,"ATTACH")||eq(key,"DURATION")||eq(key,"ATTENDEE"))e.simplified=true;
    }
    return root&&ended&&!depth?ICAL_OK:ICAL_INVALID;
}
int ical_parse(const u8 *data,u32 bytes,int timezone,AgendaImport *dest){
    if(!dest)return ICAL_INVALID;
    memset(dest,0,sizeof *dest);
    int status=parse(data,bytes,timezone,dest);
    if(status)memset(dest,0,sizeof *dest);
    return status;
}

typedef struct {char *out;int n,capacity;bool failed;} Buffer;
static void copy_bytes(Buffer *b,const char *src,int n){
    if(b->failed||n<0||n>=b->capacity-b->n){b->failed=true;return;}
    memcpy(b->out+b->n,src,n);b->n+=n;b->out[b->n]=0;
}
/* Fold at no more than 75 octets, including the continuation space.
 * A UTF-8 sequence is never split. */
static void property(Buffer *b,const char *spec,...) __attribute__((format(printf,2,3)));
static void property(Buffer *b,const char *spec,...){
    if(b->failed)return;
    char line[384];va_list va;
    va_start(va,spec);int size=vfmt(line,sizeof line,spec,va);va_end(va);
    if(size<0||size>=COUNT(line)-1){b->failed=true;return;}
    int pos=0;
    while(pos<size){
        int end=min(size,pos+(pos?74:75));
        while(end>pos&&((u8)line[end]&192)==128)end--;
        if(end==pos){b->failed=true;return;}
        if(pos)copy_bytes(b," ",1);
        copy_bytes(b,line+pos,end-pos);
        copy_bytes(b,"\r\n",2);
        pos=end;
    }
}
static bool escape(const char *src,char out[193]){
    int n=0;
    while(*src){
        if((u8)*src<32||*src==127||n>190)return false;
        if(*src==';'||*src==','||*src=='\\')out[n++]='\\';
        out[n++]=*src++;
    }
    out[n]=0;
    return n>0;
}
int ical_write(const Reminder *entries,const u8 *rules,int selected,Date utc,char *out,int capacity){
    static const char *period[PERIODS]={"","DAILY","WEEKLY;BYDAY=MO,TU,WE,TH,FR",
        "WEEKLY","WEEKLY;INTERVAL=2","MONTHLY","YEARLY","WEEKLY;BYDAY=SA,SU"};
    static const char *lead[7]={"PT0M","-PT5M","-PT10M","-PT15M","-PT30M","-PT1H","-P1D"};
    if(!out||capacity<=0||!entries||!rules||selected>=MAX_EVENTS||selected< -1)return 0;
    Buffer b={.out=out,.capacity=capacity};
    property(&b,"BEGIN:VCALENDAR");
    property(&b,"VERSION:2.0");
    property(&b,"PRODID:-//Pruva//Takvim//TR");
    property(&b,"CALSCALE:GREGORIAN");
    int count=0;
    for(int i=0;i<MAX_EVENTS&&!b.failed;i++){
        if(selected>=0&&i!=selected)continue;
        const Reminder *r=entries+i;
        if(!*r->text)continue;
        if(!agenda_date(r->year,r->month,r->day))return 0;
        int len=0;while(len<COUNT(r->text)&&r->text[len])len++;
        if(len==COUNT(r->text))return 0;
        int time=agenda_time(r->text),alarm=ALERT_TIME(rules[i]);
        char title[193];
        if(!escape(time>=0&&r->text[5]?r->text+6:r->text,title))return 0;
        property(&b,"BEGIN:VEVENT");
        property(&b,"UID:%04d%02d%02d-%d-%08x@pruva.local",r->year,r->month,r->day,i,
                 (unsigned)crc32(r->text,strlen(r->text)));
        property(&b,"DTSTAMP:%04d%02d%02dT%02d%02d%02dZ",utc.year,utc.month,utc.day,utc.hour,utc.minute,utc.second);
        if(time>=0)property(&b,"DTSTART:%04d%02d%02dT%02d%02d00",r->year,r->month,r->day,time/60,time%60);
        else property(&b,"DTSTART;VALUE=DATE:%04d%02d%02d",r->year,r->month,r->day);
        property(&b,"SUMMARY:%s",title);
        if(RECURRENCE(rules[i]))property(&b,"RRULE:FREQ=%s",period[RECURRENCE(rules[i])]);
        if(EVENT_COLOR(rules[i]))property(&b,"X-PRUVA-COLOR:%d",EVENT_COLOR(rules[i]));
        if(time>=0&&alarm!=SILENT){
            property(&b,"BEGIN:VALARM");
            property(&b,"ACTION:DISPLAY");
            property(&b,"DESCRIPTION:%s",title);
            property(&b,"TRIGGER:%s",lead[alarm]);
            property(&b,"END:VALARM");
        }
        property(&b,"END:VEVENT");
        count++;
    }
    property(&b,"END:VCALENDAR");
    return count&&!b.failed?b.n:0;
}
