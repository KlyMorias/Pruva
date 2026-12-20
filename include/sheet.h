#pragma once
#include "base.h"

enum { SHEET_COLS=26, SHEET_ROWS=256,SHEET_CELLS=SHEET_COLS*SHEET_ROWS,
       SHEET_TEXT=128*1024,SHEET_MAX=288*1024,CELL_LIMIT=384 };
typedef struct {
    int rows,cols,used;
    char delimiter;
    u8 widths[SHEET_ROWS];
    u32 index[SHEET_ROWS][SHEET_COLS];
    char text[SHEET_TEXT];
} Sheet;
typedef struct {int row,col,last_row,last_col;} Range;
typedef enum { V_BLANK,V_TEXT,V_NUMBER,V_MALFORMED,V_DIVZERO,V_CYCLE,V_RANGE,V_NOTNUM,V_LIMIT } ValueKind;
typedef struct {double number;ValueKind kind;} Value;
typedef struct {
    const Sheet *data;
    Value values[SHEET_ROWS][SHEET_COLS];
    u8 state[SHEET_ROWS][SHEET_COLS];
    int work;
} CalcTable;
static inline bool in_sheet(int y,int x){
    return y>=0&&y<SHEET_ROWS&&x>=0&&x<SHEET_COLS;
}
static inline Range cells(int y,int x,int v,int u){
    return (Range){min(y,v),min(x,u),max(y,v),max(x,u)};
}
static inline bool in_range(Range r,int y,int x){
    return y>=r.row&&y<=r.last_row&&x>=r.col&&x<=r.last_col;
}
Range sheet_extent(const Sheet *s);
void sheet_reset(Sheet *s,char separator);
const char *sheet_cell(const Sheet *s,int row,int col);
bool sheet_put(Sheet *s,int row,int col,const char *text);
bool sheet_read(Sheet *out,const void *data,int bytes,char delimiter);
int sheet_write(const Sheet *s,Range area,CalcTable *values,char separator,char *out,int size);
bool sheet_alter(Sheet *dest,const Sheet *source,Range box,const Sheet *paste,int dy,int dx);
bool sheet_sort(Sheet *out,CalcTable *table,Range area,int key,bool descending);
void sheet_shift(char out[CELL_LIMIT],const char *expr,int dy,int dx);
void sheet_calculate(CalcTable *c,const Sheet *s);
Value sheet_value(CalcTable *c,int row,int col);
void sheet_format(double n,char *out,int size);
const char *sheet_display(CalcTable *c,int row,int col,char *text,int bytes);
