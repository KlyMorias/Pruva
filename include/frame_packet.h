#pragma once
#include "base.h"
/* All offsets are relative to WORKER_BASE. Capacity, offsets and geometry
 * are supplied by the supervisor in the read-only input page. */
typedef struct {
    u32 width,height,codec,stride,top_down;
    u32 length,image,scratch,capacity;
} FrameJob;

/* A still image reuses the packet decoder with bounded output dimensions.
 * The first word remains the status word for the movie protocol. */
enum { FRAME_STILL=0x54534950 };
typedef struct {u32 success,width,height;} FrameReply;
