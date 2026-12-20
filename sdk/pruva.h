#ifndef PRUVA_USER_ABI_H
#define PRUVA_USER_ABI_H

/* Pruva application ABI v1. Programs run at CPL 3 and use a fixed virtual
 * address range. No kernel addresses or driver handles cross the boundary. */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define PVA_BASE       UINT64_C(0x400000000000)
#define PVA_DATA       0x040000
#define PVA_INPUT      0x0a0000
#define PVA_OUTPUT     0x0a1000
#define PVA_STORE      0x190000
#define PVA_STORE_SIZE 65536u
#define PVA_STACK      0x1c0000
#define PVA_END        0x200000
#define PVA_MAGIC      0x31415650u
#define PVA_ABI        1u
#define PVA_W 640
#define PVA_H 360
#define PVA_LABELS 48

typedef struct {
    uint32_t magic,abi,start,extent;
} PvaHeader;

enum {PVA_PRESENT=1,PVA_EXIT=2,PVA_YIELD=3,PVA_SAVE=5,PVA_RESTORE=6};
enum {PVA_SAVE_FAILED=0,PVA_SAVE_QUEUED=1,PVA_SAVE_MEMORY=2,PVA_SAVE_BUSY=3};
enum {PVA_ALIGN_LEFT,PVA_ALIGN_CENTER,PVA_ALIGN_RIGHT};
enum {PVA_BUTTON_LEFT=1,PVA_BUTTON_RIGHT=2};
enum {PVA_SHIFT=1,PVA_CONTROL=2};
typedef struct {
    uint64_t ms;
    uint32_t seed;
    int32_t year,month,day,hour,minute,second;
    int32_t x,y,buttons,pressed,released,scroll;
    int32_t key,mods;
    uint32_t character;
    int32_t focused,dark,reduced_motion;
    uint8_t held[256];
    /* v1 extension. Records are scoped to the SHA-256 of this binary.
     * Save requests are asynchronous, like document edits. */
    uint32_t saved_bytes,store_capacity,accent;
} PvaInput;

typedef struct {
    int32_t x,y,scale,align;
    uint32_t color;
    char text[96];
} PvaLabel;

typedef struct {
    uint32_t pixels[PVA_H][PVA_W];
    uint32_t count;
    PvaLabel labels[PVA_LABELS];
} PvaSurface;
_Static_assert(sizeof(PvaInput)<=4096,"Input fits one page");
_Static_assert(PVA_OUTPUT+sizeof(PvaSurface)<=PVA_STORE-4096,"Output guard page");
_Static_assert(PVA_STORE+PVA_STORE_SIZE<=PVA_STACK-4096,"Leave stack guard page");

#ifndef PRUVA_SUPERVISOR
#define pruva ((const volatile PvaInput *)(PVA_BASE+PVA_INPUT))
#define view ((PvaSurface *)(PVA_BASE+PVA_OUTPUT))
#define pruva_record ((uint8_t *)(PVA_BASE+PVA_STORE))
static inline uint64_t pva_call(uint64_t service,uint64_t arg){
    __asm__ volatile("int $0x81":"+a"(service):"D"(arg):"memory","cc");
    return service;
}
/* At launch pruva_record already contains the last saved bytes. Only
 * these fixed pages are copied. Zero cannot erase data, deletion is
 * managed by the user in Atölye. Check store_capacity on older builds. */
static inline unsigned save_record(uint32_t bytes){
    if(!bytes||bytes>pruva->store_capacity)return PVA_SAVE_FAILED;
    return (unsigned)pva_call(PVA_SAVE,bytes);
}
static inline unsigned restore_record(void){
    return pruva->store_capacity?(unsigned)pva_call(PVA_RESTORE,0):0;
}
static inline void present_frame(unsigned delay_ms){pva_call(PVA_PRESENT,delay_ms);}
static inline void yield_cpu(void){pva_call(PVA_YIELD,0);}
__attribute__((noreturn)) static inline void quit(void){pva_call(PVA_EXIT,0);__builtin_unreachable();}
static inline void label(int x,int y,int scale,int align,unsigned color,const char *s){
    if(view->count>=PVA_LABELS)return;
    PvaLabel *l=&view->labels[view->count++];
    l->x=x;l->y=y;l->scale=scale;l->align=align;l->color=color;
    int i=0;for(;s[i]&&i+1<(int)sizeof(l->text);i++)l->text[i]=s[i];
    l->text[i]=0;
}
__attribute__((noreturn)) void pruva_main(void);
#endif
#endif
