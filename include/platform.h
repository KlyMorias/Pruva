#ifndef PRUVA_PLATFORM_H
#define PRUVA_PLATFORM_H
#include "base.h"
typedef struct {int year,month,day,hour,minute,second;} Date;
extern char cpu_name[64];
extern u32 tsc_mhz;
extern bool use_irq_timer;
void platform_init(void);
void *map_mmio(u64 phys,u64 length);
void cpu_idle(void);
u64 cpu_idle_ms(void);
void reboot(void) NORETURN;
void poweroff(void) NORETURN;
Date get_date(int utc_offset_minutes);
Date shift_date(Date date,int minutes);
int month_days(int y,int m);
int day_of_week(int y,int m,int d); /* Monday is 0 */
u32 random32(void);
void tone(u32 hz);
void speaker_stop(void);
void print_trap(u64 *regs);
#endif
