#pragma once
#include "ui.h"

typedef struct {int id;u32 revision;} FileRef;
void clipboard_record(void);
void clipboard_picture(int id);
int clipboard_picture_id(void);
void clipboard_cells(int row,int col,bool relative);
void clipboard_files(const int *ids,const u32 *versions,int n);
void clipboard_lock(void);
void clipboard_open(void);
void clipboard_draw(void);
void clipboard_input(Event e,Hit h);
void clipboard_closed(void);
void files_forget_copy(void);
bool files_can_type(void);
void files_history(const FileRef *items,int count,bool paste_now);
void sheet_clip_origin(int row,int col,bool relative);
