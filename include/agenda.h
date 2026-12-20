#pragma once
#include "fs.h"

/* Exactly one byte per slot in the original preference padding. Zero is
 * the historic behavior, with an alert for a time prefix and no repeat.
 * A repeating series occupies a single reminder for its entire lifetime. */
enum { REPEAT_NONE,DAILY,WORKDAYS,WEEKLY,BIWEEKLY,MONTHLY,YEARLY,WEEKEND,PERIODS };
enum { AT_START,FIVE,TEN,FIFTEEN,HALF_HOUR,ONE_HOUR,ONE_DAY,SILENT,ALARMS };
#define RECURRENCE(r) ((r)&7)
#define ALERT_TIME(r) (((r)>>3)&7)
#define EVENT_COLOR(r) (((r)>>6)&3)
static inline u8 event_style(int repeat,int alarm,int color){
    return (repeat&7)|((alarm&7)<<3)|((color&3)<<6);
}
extern const int advance_minutes[ALARMS];
int agenda_time(const char *s);
bool agenda_date(int y,int m,int d);
bool agenda_match(const Reminder *r,u8 rule,int y,int m,int d);
int agenda_number(int y,int m,int d);
bool agenda_alert(const Reminder *r,u8 rule,Date current,int tolerance,Date *target);
static inline Date agenda_start(const Reminder *r){
    return (Date){.year=r->year,.month=r->month,.day=r->day};
}

enum { ICAL_MAX=512*1024,ICAL_OUTPUT=48*1024 };
typedef struct {
    Reminder events[MAX_EVENTS];
    u8 rules[MAX_EVENTS];
    int count,skipped,simplified,duplicates;
} AgendaImport;
enum { ICAL_OK,ICAL_INVALID,ICAL_FULL,ICAL_LIMIT };
int ical_parse(const u8 *data,u32 bytes,int timezone,AgendaImport *dest);
int ical_write(const Reminder *entries,const u8 *rules,int selected,Date utc,char *out,int capacity);
