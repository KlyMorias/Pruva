#include "agenda.h"
const int advance_minutes[ALARMS]={0,5,10,15,30,60,1440,-1};
int agenda_time(const char *s){
    if(!s||strlen(s)<5||s[2]!=':'||(s[5]&&s[5]!=' '))return -1;
    for(int i=0;i<5;i++)if(i!=2&&(s[i]<'0'||s[i]>'9'))return -1;
    int h=(s[0]-'0')*10+s[1]-'0',m=(s[3]-'0')*10+s[4]-'0';
    if(h>=24||m>=60)return -2;
    return h*60+m;
}
bool agenda_date(int y,int m,int d){
    return y>=1900&&y<=2199&&m>=1&&m<=12&&d>=1&&d<=month_days(y,m);
}
int agenda_number(int y,int m,int d){
    static const int start[]={0,31,59,90,120,151,181,212,243,273,304,334};
    int n=y-1;
    return n*365+n/4-n/100+n/400+start[clamp(m-1,0,11)]+(m>2&&month_days(y,2)==29)+d;
}
bool agenda_match(const Reminder *r,u8 rule,int y,int m,int d){
    if(!r||!*r->text||!agenda_date(y,m,d))return false;
    if(y<r->year||(y==r->year&&(m<r->month||(m==r->month&&d<r->day))))return false;
    if(y==r->year&&m==r->month&&d==r->day)return true;
    switch(RECURRENCE(rule)){
        case DAILY:return true;
        case WORKDAYS:return day_of_week(y,m,d)<5;
        case WEEKEND:return day_of_week(y,m,d)>=5;
        case WEEKLY:return day_of_week(y,m,d)==day_of_week(r->year,r->month,r->day);
        case BIWEEKLY:return (agenda_number(y,m,d)-agenda_number(r->year,r->month,r->day))%14==0;
        case MONTHLY:return d==r->day;
        case YEARLY:return m==r->month&&d==r->day;
        default:return false;
    }
}
/* Check the date of the next occurrence, even if the notification falls
 * before midnight. A short catch-up window covers a busy main loop. */
bool agenda_alert(const Reminder *r,u8 rule,Date current,int tolerance,Date *target){
    int t=agenda_time(r->text),lead=advance_minutes[ALERT_TIME(rule)];
    if(t<0||lead<0||!target)return false;
    Date d=shift_date(current,lead);
    int delta=d.hour*60+d.minute-t;
    if(delta<0)delta+=1440;
    if(delta>clamp(tolerance,0,15))return false;
    d=shift_date(d,-delta);
    if(!agenda_match(r,rule,d.year,d.month,d.day))return false;
    *target=d;return true;
}
