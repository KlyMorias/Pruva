#pragma once
#include "desktop.h"
void alerts_open(void);
void alerts_draw(void);
void alerts_input(Event e,Hit h);
int alerts_new(void);
void calendar_alert(Date occurrence,const char *message);
bool alerts_post(int symbol,const char *text);
