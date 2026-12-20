#pragma once
#include "desktop.h"
typedef struct { char value[PASS_CAP]; int length; } Secret;
bool secret_input(Secret *s,Event e);
void secret_field(Rect r,int action,int index,const Secret *s,bool focused,bool glass);
void lock_begin(void);
void lock_automatic(void);
u64 idle_duration(void);
void lock_draw(void);
void lock_input(Event e,Hit h);
void lock_tick(void);
