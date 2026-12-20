#pragma once
#include "input.h"

/* Offsets refer to bytes in a NUL-terminated UTF-8 document. */
typedef struct {int start,end;} Match;
typedef struct {Match selected;int index,count;} Search;
Search text_search(const char *s,const char *term,bool exact,int from,bool backwards);
int text_replace_all(const char *s,const char *term,const char *replacement,bool exact,char *dst,int size);
int word_left(const char *s,int pos);
int word_right(const char *s,int pos);
