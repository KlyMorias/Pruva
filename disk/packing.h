#pragma once
#include "care.h"

typedef struct {u64 lo,hi;} Range; /* half-open, measured in store records */
typedef struct {int id;u64 lba;} Move;
typedef struct {
    Range used[FS_MAX*2],gap[FS_MAX+1],original[FS_MAX+1];
    int id[FS_MAX];
    unsigned n;
    Move move[FS_MAX];
    StoreSpace space;
    u64 base,limit;
    unsigned stride;
} Plan;

bool packing_plan(Plan *p,const State *tree,u64 base,u32 stride,u64 blocks);
