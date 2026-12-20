/* Reserved low physical memory. Firmware relinquishes one contiguous area
 * below 4 GiB, identity mapped by both boot paths. Persistent objects and
 * DMA descriptors grow up. Reusable page runs are placed top down, with
 * a guaranteed low-water mark for drivers, windows and the file cache.
 *
 * Only the kernel main loop allocates. IRQ handlers and ring 3 never
 * mutate these descriptors. Addresses never come from a user program.
 */
#include "base.h"

enum { PAGE=4096, RESERVE=112<<20, RUNS=256 };
typedef struct {u32 start,end;} Run;
static Run live[RUNS];             /* Descending by physical address. */
static int count;
static u64 base,limit,low;
u64 heap_used;

void arena_init(void){
    base=boot->arena;
    if(!base||(base&(PAGE-1))||boot->arena_mib<ARENA_MIN_MIB||
       boot->arena_mib>ARENA_MIB)panic("Gecersiz bellek alani");
#ifndef HOSTED
    if(base>0x100000000ull-((u64)boot->arena_mib<<20))panic("Gecersiz fiziksel adres");
#endif
    limit=(u64)boot->arena_mib<<20;
    count=0;heap_used=low=HEAP_OFF;
    logf_("Memory: arena=%u MiB page=%d\n",boot->arena_mib,PAGE);
}
void *alloc(size_t n,size_t alignment){
    if(!n||!alignment||alignment>(2ull<<20)||(alignment&(alignment-1)))panic("Gecersiz bellek istegi");
    /* Alignment is physical, not relative to a 4 KiB-aligned UEFI base. */
    u64 start=align_up(base+low,alignment)-base;
    u64 ceiling=count?live[count-1].start:limit;
    if(start>=ceiling||n>ceiling-start)panic("Ayrilabilen bellek doldu");
    heap_used+=start+n-low;low=start+n;
    void *p=(void*)(base+start);
    memset(p,0,n);return p;
}
static u64 floor_address(void){
    return low<RESERVE?RESERVE:align_up(low,PAGE);
}
size_t page_largest(void){
    u64 top=limit,largest=0;
    for(int i=0;i<=count;i++){
        u64 end=i==count?floor_address():live[i].end;
        if(top>end&&top-end>largest)largest=top-end;
        if(i<count)top=live[i].start;
    }
    return count==RUNS?0:largest;
}
void *page_acquire(size_t n){
    if(!n||n>limit||count==RUNS)return NULL;
    n=align_up(n,PAGE);
    u64 top=limit;
    for(int i=0;i<=count;i++){
        u64 end=i==count?floor_address():live[i].end;
        if(top>=end+n){
            memmove(live+i+1,live+i,(count-i)*sizeof(Run));
            live[i]=(Run){top-n,top};count++;heap_used+=n;
            void *p=(void*)(base+top-n);
            memset(p,0,n);return p;
        }
        if(i<count)top=live[i].start;
    }
    return NULL;
}
/* Shrink in place after a bounded variable-sized receive. The old tail is
 * cleared before its pages can be reused by other components. */
bool page_trim(void *p,size_t n){
    if(!p||!n||n>limit)return false;
    for(int i=0;i<count;i++){
        if((u64)p!=base+live[i].start)continue;
        u64 length=live[i].end-live[i].start;
        if(n>length)return false;
        u64 keep=align_up(n,PAGE);
        memset((u8*)p+n,0,length-n);
        __asm__ volatile(""::"r"(p):"memory");
        heap_used-=length-keep;live[i].end=live[i].start+keep;
        return true;
    }
    return false;
}
bool page_release(void *p){
    if(!p)return false;
    for(int i=0;i<count;i++){
        if((u64)p!=base+live[i].start)continue;
        size_t bytes=live[i].end-live[i].start;
        memset(p,0,bytes);
        /* The released contents may have included private user data. */
        __asm__ volatile(""::"r"(p):"memory");
        heap_used-=bytes;
        --count;
        memmove(live+i,live+i+1,(count-i)*sizeof(Run));
        live[count]=(Run){0};return true;
    }
    return false;
}
