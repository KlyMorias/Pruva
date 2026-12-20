#pragma once
#include "base.h"

/* Bounded UTF-8 XML reader for Office document parts. No resolver, DTD,
 * external entities, network calls, or active content. SAX-like events
 * refer to the input and last until the next call. */
enum { X_BAD=-1,X_EOF=0,X_BEGIN,X_END,X_TEXT,X_NEST=64,X_ATTR=64 };
typedef struct {const char *p;int n;} Slice;
typedef struct {
    const char *p,*end;
    Slice path[X_NEST],name,text,key[X_ATTR],value[X_ATTR];
    int depth,attrs,kind;
    bool root,closing,raw;
} Xml;
void xml_begin(Xml *xml,const char *data,u32 size);
int xml_next(Xml *xml);
int xml_text(const Xml *xml,char *dst,int cap);
int xml_attr(const Xml *xml,const char *key,char *dst,int cap);
bool xml_named(const Xml *xml,const char *key);
bool xml_under(const Xml *xml,const char *name);
int xml_number(const char *s,int def);
int xml_int(const Xml *xml,const char *key,int def);
bool xml_is(const Xml *xml,const char *key,const char *value);
