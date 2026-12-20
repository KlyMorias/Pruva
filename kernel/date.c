#include "platform.h"
#ifndef HOSTED
#include "io.h"
static u8 cmos(u8 i){out8(0x70,i);return in8(0x71);}
static int bcd(u8 v,bool binary){return binary?v:10*(v>>4)+(v&15);}
#endif
int month_days(int y,int m){
    static const int days[12]={31,28,31,30,31,30,31,31,30,31,30,31};
    return days[clamp(m-1,0,11)]+(m==2&&y%4==0&&(y%100!=0||y%400==0));
}
int day_of_week(int y,int m,int d){
    static const int off[12]={0,3,2,5,0,3,5,1,4,6,2,4};
    if(m<3)y--;
    return (y+y/4-y/100+y/400+off[clamp(m-1,0,11)]+d+6)%7;
}
Date shift_date(Date t,int off){
    int min=t.hour*60+t.minute+off;
    while(min>=1440){
        min-=1440;
        if(++t.day>month_days(t.year,t.month)){
            t.day=1;if(++t.month>12){t.month=1;t.year++;}
        }
    }
    while(min<0){
        min+=1440;
        if(--t.day<1){
            if(--t.month<1){t.month=12;t.year--;}
            t.day=month_days(t.year,t.month);
        }
    }
    t.hour=min/60;t.minute=min%60;return t;
}
#ifndef HOSTED
Date get_date(int utc_offset_minutes){
    Date t={0};
    for(int attempt=0;attempt<3;attempt++){
        for(int i=0;i<10000&&(cmos(10)&128);i++)relax();
        u8 mode=cmos(11),sec=cmos(0),h=cmos(4);
        bool binary=mode&4;
        t.second=bcd(sec,binary);t.minute=bcd(cmos(2),binary);
        t.hour=bcd(h&127,binary);
        if(!(mode&2))t.hour=t.hour%12+((h&128)?12:0);
        t.year=2000+bcd(cmos(9),binary);
        t.month=bcd(cmos(8),binary);t.day=bcd(cmos(7),binary);
        if(cmos(0)==sec)break;
    }
    if(t.year>2099||t.month<1||t.month>12||t.hour>23||t.minute>59||t.second>60||t.day<1||t.day>month_days(t.year,t.month))
        t=(Date){2026,1,1,0,0,0};
    return shift_date(t,utc_offset_minutes);
}
#endif
