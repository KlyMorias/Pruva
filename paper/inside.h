#pragma once
#include "paper.h"
#include "typeface.h"
enum { PDF_NONE,PDF_WORD,PDF_NAME,PDF_STRING,PDF_HEX,PDF_ARRAY,PDF_DICT,PDF_REF,PDF_NUMBER };
enum { OBJ_MAX=32768,PDF_DEPTH=30,XREF_CHAIN=32,EXPANDED=16<<20 };
typedef struct {const u8 *p,*end;} Scan;
typedef struct {const u8 *p;u32 n;int kind;} Token;
typedef struct {const u8 *p;u32 n;bool jpeg;} StreamData;
typedef struct {u32 pos;u16 slot;u8 type,state;} Entry;
typedef struct {
    Token object,resources;
    double x0,y0,x1,y1;
    int angle;
} Leaf;
struct Book {
    const u8 *input;
    u32 length;
    int error;
    u32 used,permanent,base;
    u64 gas;
    int depth,pages;
    Token root;
    Typeface bold;
    Entry *entries;
    Token *objects;
    Leaf *page;
    u8 page_seen[OBJ_MAX/8];
};
static inline bool spend(Book *b,u64 units){
    if(b->error)return false;
    if(b->gas<units){b->error=PAPER_LIMIT;return false;}
    b->gas-=units;return true;
}
static inline u32 left(Book *b){return b->permanent-b->used;}
static inline void *space(Book *b,u32 bytes){
    u64 size=align_up(bytes,16);
    if(b->error)return NULL;
    if(size>left(b)){b->error=PAPER_MEMORY;return NULL;}
    void *p=(u8*)b+b->used;b->used+=size;return p;
}
static inline void *zeroed(Book *b,u32 n){
    void *p=space(b,n);if(p)memset(p,0,n);return p;
}
static inline bool ws(int c){return c==0||c==9||c==10||c==12||c==13||c==32;}
static inline bool delim(int c){
    return ws(c)||c=='('||c==')'||c=='<'||c=='>'||c=='['||c==']'||c=='/'||c=='%';
}
static inline bool digit(int c){return c>='0'&&c<='9';}
static inline int nibble(int c){
    if(digit(c))return c-'0';
    c|=32;
    return c>='a'&&c<='f'?c-'a'+10:-1;
}
static inline bool literal(Token t,const char *s){
    return t.n&&t.n==strlen(s)&&!memcmp(t.p,s,t.n);
}
static inline bool name(Token t,const char *s){return t.kind==PDF_NAME&&literal(t,s);}
static inline bool op(Token t,const char *s){return t.kind==PDF_WORD&&literal(t,s);}
static inline bool same(Token a,Token b){
    return a.kind==b.kind&&a.n==b.n&&(!a.n||!memcmp(a.p,b.p,a.n));
}
static inline bool is_string(Token t){return t.kind==PDF_STRING||t.kind==PDF_HEX;}
static inline Scan view(Token v){return v.p?(Scan){v.p,v.p+v.n}:(Scan){0};}
static inline Scan members(Token v){
    if(v.kind!=PDF_DICT&&v.kind!=PDF_ARRAY)return (Scan){0};
    int skip=v.kind==PDF_DICT?2:1;
    return (Scan){v.p+skip,v.p+v.n-skip};
}
static inline Scan stream_view(StreamData d){return d.p?(Scan){d.p,d.p+d.n}:(Scan){0};}
void pdf_skip(Scan *s);
Token pdf_read(Book *b,Scan *s,bool refs);
Token pdf_find(Book *b,Token dict,const char *key);
Token pdf_named(Book *b,Token dict,Token key);
Token pdf_resolve(Book *b,Token value);
Token pdf_get(Book *b,Token dict,const char *key);
int number(Token t,int def);
double real(Token t,double def);
int pdf_integer(Book *b,Token dict,const char *key,int def);
bool pdf_numbers(Book *b,Token v,double *a,int count);
int pdf_string(Token t,u8 *out,u32 cap);
StreamData pdf_decode(Book *b,Token dict);
int pdf_ref_id(Token t);
