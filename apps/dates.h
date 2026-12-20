#pragma once
#include "apps.h"
#include "agenda.h"
enum { CAL_MAIN,CAL_EDIT,CAL_PREVIEW };
extern const char *const periods[PERIODS];
extern const char *const warnings[ALARMS];
int calendar_sheet(void);
void calendar_idle(void);
void calendar_edit(int id,Date date,int field);
void calendar_preview(int id);
void calendar_export(int id,bool send);
void calendar_form(Rect r);
void calendar_input(Event e,Hit h);
void calendar_changed(int id,bool imported);
Color calendar_dot(int index);
