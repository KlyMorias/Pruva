#pragma once
#include "avi.h"
#include "task.h"
#include "frame_packet.h"

typedef struct {
    const Avi *clip;
    Task task;
    u8 *arena;
    u32 room,pixels,work,capacity,index,filled;
    bool decoding,active;
    int surface;
} Frames;
bool frames_open(Frames *f,const Avi *clip);
void frames_close(Frames *f);
bool frames_begin(Frames *f,u32 index);
int frames_step(Frames *f);
const u32 *frames_pixels(const Frames *f);
