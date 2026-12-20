#pragma once
#include "desktop.h"

/* A native modal for files in PruvaFS. The dialog never retains a raw
 * pointer to file contents across frames. Saving creates a new entry and
 * always asks for another name on conflict. */
typedef const char *(*SaveInto)(int context,int folder,const char *name);
void picker_open(int app,int type,int directory);
void picker_save(int context,int type,int directory,const char *initial,SaveInto save);
bool picker_active(void);
void picker_draw(void);
void picker_input(Event e,Hit h);
