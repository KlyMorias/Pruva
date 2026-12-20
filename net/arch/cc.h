#ifndef PRUVA_LWIP_CC_H
#define PRUVA_LWIP_CC_H
#include "base.h"
#define LWIP_NO_CTYPE_H 1
#define LWIP_NO_UNISTD_H 1
typedef ptrdiff_t ssize_t;
#ifndef SSIZE_MAX
#define SSIZE_MAX PTRDIFF_MAX
#endif
#define LWIP_PLATFORM_DIAG(x) do { logf_ x; } while(0)
#define LWIP_PLATFORM_ASSERT(x) do { logf_("lwIP: %s at %s, line %d\n",(x),__FILE__,__LINE__);panic("TCP/IP"); } while(0)
u32 net_random(void);
#define LWIP_RAND() net_random()
#endif
