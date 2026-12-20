#pragma once
#include "base.h"

/* A fork/join call always returns with every row complete. Functions work
 * on disjoint ranges, use only their stack and the supplied buffers and
 * never allocate, block, or call another parallel function. */
typedef void (*RowTask)(void *ctx,int start,int end);
#ifdef HOSTED
static inline void parallel_rows(void *ctx,int start,int end,int grain,RowTask draw){
    if(end<=start)return;
    /* Exercise non-zero starting offsets in sanitizer tests. */
    if(end-start>grain){
        int split=start+(end-start)/3;
        if(split>start){draw(ctx,start,split);start=split;}
    }
    draw(ctx,start,end);
}
static inline int processors_online(void){return 1;}
static inline int processors_present(void){return 1;}
static inline u64 parallel_count(void){return 0;}
#else
void parallel_rows(void *ctx,int start,int end,int grain,RowTask draw);
int processors_online(void);
int processors_present(void);
u64 parallel_count(void);
void parallel_init(void);
#endif
