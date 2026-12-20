#pragma once
#include "appdata.h"
u8 *fs_record_pool(void);
bool appdata_image_valid(const State *tree,const u8 *data,u32 *bytes);
bool appdata_valid(u32 *bytes);
