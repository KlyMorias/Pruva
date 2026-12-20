#pragma once
#include "office.h"
void print_rich(const char *name,const RichText *doc);
void print_note(const char *name,const char *text);
void print_table(const char *name,CalcTable *table);
void print_image(const char *name,const u32 *pixels,int w,int h);
