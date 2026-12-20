#pragma once
#include "desktop.h"

int dock_items(int *entries);
void dock_slot(int a,Rect area);
bool dock_dragging(int a);
void dock_drag_draw(Rect area);
void dock_grab(int app,Event e);
bool dock_move(Event e);
bool dock_release(Event e);
void dock_cancel(void);
void dock_context(int app,int x,int y);
void dock_menu(void);
void dock_input(Event e,Hit h);
void dock_shortcut(int position);
