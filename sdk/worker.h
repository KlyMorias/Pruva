#pragma once
/* Internal, dynamically mapped worker arena. The supervisor is the only
 * allocator. Its pages are non-executable wherever the CPU supports NX. */
#define WORKER_BASE (PVA_BASE+PVA_END)
#define WORKER_LIMIT (64u*1024*1024)
enum {WORKER_RETURN=4};
