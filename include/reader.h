#pragma once
#include "http.h"
enum { READER_WORDS=15000, READER_TEXT=160*1024, READER_LINKS=128, READER_IMAGES=12 };
enum { WORD_NORMAL, WORD_BOLD, WORD_SUBTITLE, WORD_TITLE };
typedef struct {
    int offset,x,y;
    u16 width;
    u8 link,style,space,picture,control;
} Word;
enum { FORM_LIMIT=8,FIELD_LIMIT=48,OPTION_LIMIT=96 };
enum { FIELD_NOTICE,FIELD_TEXT,FIELD_CHECK,FIELD_RADIO,FIELD_SELECT,FIELD_HIDDEN,FIELD_SUBMIT };
typedef struct {
    char action[URL_SIZE];
    int submit,first;
    bool valid,closed;
} WebForm;
typedef struct {
    char name[80],value[256],label[100];
    u8 form,type,start,options,choice;
    bool checked,required,readonly;
} WebField;
typedef struct {
    char label[100],value[160];
} WebChoice;
typedef struct {
    int count,used,nlinks,images;
    int forms,fields,choices;
    WebForm form[FORM_LIMIT+1];
    WebField field[FIELD_LIMIT+1];
    WebChoice choice[OPTION_LIMIT+1];
    char title[128],source[READER_IMAGES+1][URL_SIZE];
    bool shortened;
    Word words[READER_WORDS];
    char text[READER_TEXT];
    char links[READER_LINKS+1][URL_SIZE];
} Article;
void read_article(Article *doc,const Response *r);
int article_text(const Article *doc,char *out,int size);
bool web_field_active(const Article *doc,int index);
void web_field_toggle(Article *doc,int index,int direction);
enum { FORM_OK,FORM_BLOCKED,FORM_REQUIRED,FORM_LENGTH };
int web_form_request(const Article *doc,const Address *base,int index,char out[URL_SIZE],int *missing);
