#pragma once
#include "fs.h"

/* One approved, fixed-length transfer into private PruvaStore records.
 * A directory entry is published only by download_finish. */
const char *download_begin(const char *name,u32 length);
bool download_data(const u8 *bytes,u32 count);
int download_finish(void);
bool download_active(void);
void download_cancel(void);
