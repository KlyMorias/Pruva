#ifndef PRUVA_BASE_H
#define PRUVA_BASE_H
#include "boot.h"
#include <stdarg.h>
#include <string.h>

typedef uint8_t u8;
typedef int8_t i8;
typedef uint16_t u16;
typedef int16_t i16;
typedef uint32_t u32;
typedef int32_t i32;
typedef uint64_t u64;
typedef int64_t i64;
#define COUNT(a) ((int)(sizeof(a)/sizeof(*(a))))
#define PACK __attribute__((packed))
#define ALIGN(n) __attribute__((aligned(n)))
#define NORETURN __attribute__((noreturn))
static inline int min(int a,int b){return a<b?a:b;}
static inline int max(int a,int b){return a>b?a:b;}
static inline int clamp(int a,int low,int high){return min(high,max(low,a));}
static inline int abs_i(int a){return a<0?-a:a;}
static inline u64 align_up(u64 x,u64 n){return (x+n-1)&~(n-1);}
void strcopy(char *to,const char *s,int size);
void stradd(char *to,const char *s,int size);
#define COPY(d,s) strcopy((d),(s),sizeof(d))
#define CAT(d,s) stradd((d),(s),sizeof(d))
int fmt(char *to,int capacity,const char *format,...) __attribute__((format(printf,3,4)));
#define FMT(d,...) fmt((d),sizeof(d),__VA_ARGS__)
int vfmt(char *to,int capacity,const char *format,va_list va);
int parse_int(const char *s);
void serial_init(void);
void logf_(const char *fmt,...) __attribute__((format(printf,1,2)));
void *alloc(size_t bytes,size_t alignment);
void arena_init(void);
void *page_acquire(size_t bytes);
bool page_release(void *p);
bool page_trim(void *p,size_t bytes);
size_t page_largest(void);
extern BootInfo *boot;
extern const Payload *payload;
extern u64 heap_used;
void init_memory(BootInfo *b);
NORETURN void panic(const char *reason);
u64 millis(void);
void delay_us(u32 us);
#endif
