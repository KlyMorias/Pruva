#pragma once
#include "base.h"

/* A recording is stored as signed 16-bit PCM. Speech uses a low pass
 * filter before decimating to 16 kHz. Studio preserves both channels. */
enum { RECORD_PAGE=512*1024,RECORD_PARTS=96,RECORD_MAX=RECORD_PAGE*RECORD_PARTS,
       RECORD_SECONDS=15*60,RECORD_HEADER=44,RECORD_PEAKS=512 };
typedef struct {
    u8 *parts[RECORD_PARTS];
    int limit,bytes,channels,hz;
    int peak,level,columns,phase,current;
    i16 filter[64];
    unsigned write;
    u16 graph[RECORD_PEAKS];
} Recording;
typedef struct {
    const Recording *rec;
    int offset;
} RecordSource;
void record_init(Recording *r,bool stereo,int capacity);
void record_reset(Recording *r);
void record_gap(Recording *r);
bool record_pcm(Recording *r,const i16 *stereo,int frames);
bool record_read(void *source,u8 *dest,u32 bytes);
static inline int record_rate(const Recording *r){return r->hz*r->channels*2;}
