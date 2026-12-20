#pragma once
#include "exchange.h"

bool exfat_mount(Fat *v,Drive *drive,u64 start,u64 count);
int exfat_list(Fat *v,const FatItem *dir,FatItem *items,int capacity,bool *truncated);
bool exfat_begin(FatStream *s,Fat *v,const FatItem *item);
bool exfat_read(FatStream *s,u8 *dest,u32 bytes);
