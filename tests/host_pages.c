/* Host-only allocator shim for unit tests that do not boot the kernel. */
#include "base.h"
#include <stdlib.h>
void *page_acquire(size_t n){return n&&n<=(128ull<<20)?calloc(n,1):NULL;}
bool page_release(void *p){if(!p)return false;free(p);return true;}
size_t page_largest(void){return 128ull<<20;}
