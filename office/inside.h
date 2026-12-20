#pragma once
#include "office.h"
#include "input.h"
#include "xml.h"
#include "zip.h"

enum { OFFICE_STYLE_LIMIT=512 };
typedef struct {
    const u8 *file;
    u32 size;
    OfficeResult *output;
    ZipIndex zip;
    Xml xml;
    u8 *part,*arena;
    u32 capacity,free;
} Reader;
void *allocate_part(Reader *r,u32 bytes);
int open_part(Reader *r,const char *name,bool optional);
int office_word(Reader *r,bool odt);
int office_book(Reader *r,bool ods,int index);
/* Translate only local, scalar arithmetic and our five aggregates.
 * Import emits a leading '='. Export emits OOXML / OpenFormula syntax. */
bool office_expression(const char *src,char *dst,bool ods,bool export);
