#pragma once
#include "sheet.h"
/* Inline attributes apply to one complete UTF-8 character. All bytes
 * through the paragraph terminator share the same paragraph attributes.
 * The last paragraph ends at text[length], even if it is empty. */
enum { RICH_CAP=96*1024, RICH_COLORS=10, RICH_SIZES=9 };
enum { R_BOLD=1,R_ITALIC=2,R_UNDERLINE=4,R_STRIKE=8,R_MARK=16,R_CODE=32,
       R_FG=0x3c0,R_SIZE=0x3c00,R_FLAGS=0x3fff };
enum { P_BODY=0,P_TITLE,P_HEAD,P_SUBHEAD,P_QUOTE,P_STYLE=7,
       P_CENTER=8,P_RIGHT=16,P_ALIGN=24,P_BULLET=32,P_NUMBER=64,P_LIST=96,P_BREAK=128 };
typedef struct {
    int length;
    char text[RICH_CAP];
    u16 run[RICH_CAP];
    u8 para[RICH_CAP];
} RichText;
static inline int rich_color(int style){return (style&R_FG)>>6;}
static inline int rich_size(int style){return (style&R_SIZE)>>10;}
extern const u32 rich_palette[RICH_COLORS];
extern const u8 rich_points[RICH_SIZES];
bool rich_valid(const RichText *d);
bool rich_insert(RichText *d,int start,int end,const char *s,int bytes,u16 style,u8 para);
bool rich_append(RichText *d,const char *s,int bytes,u16 style,u8 para);
void rich_style(RichText *d,int a,int b,int mask,int value);
void rich_paragraph(RichText *d,int a,int b,int mask,int value);
int rich_start(const RichText *d,int position);
int rich_end(const RichText *d,int position);
int rich_tone(u32 rgb);
int rich_point(int points);
enum { OFFICE_DOCX=1,OFFICE_ODT,OFFICE_XLSX,OFFICE_ODS };
enum { OFFICE_OK,OFFICE_INVALID,OFFICE_LIMIT,OFFICE_UNSUPPORTED,OFFICE_NO_MEMORY,OFFICE_ERROR };
enum { OFFICE_PICTURES=1,OFFICE_TABLES=2,OFFICE_FIELDS=4,OFFICE_STYLES=8,OFFICE_FORMULAS=16,
       OFFICE_MULTIPLE=32,OFFICE_OUTSIDE=64,OFFICE_OBJECTS=128 };
enum { OFFICE_SHEETS=32,OFFICE_NAME=96,OFFICE_BYTES=8<<20,OFFICE_SCRATCH=14<<20 };
typedef struct {
    int status,flags,count,selected;
    char names[OFFICE_SHEETS][OFFICE_NAME];
    union {RichText rich;Sheet grid;};
} OfficeResult;
typedef struct {int format,index;u32 size,capacity;} OfficeRequest;
int office_open(const u8 *data,u32 size,int format,int index,OfficeResult *result,void *scratch,u32 bytes);
u32 office_document(const RichText *document,int format,u8 *dest,u32 capacity);
u32 office_workbook(CalcTable *table,int format,u8 *dest,u32 capacity);
