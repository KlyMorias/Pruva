#ifndef PRUVA_WAVE_H
#define PRUVA_WAVE_H
#include "base.h"
enum { PCM_OUT=48000 };
enum { MEDIA_WAV=0,MEDIA_MP3=1,MEDIA_FLAC=2 };
int audio_format(const u8 *p,u32 available,u32 bytes);
/* Relative offsets only. Files may move inside the PruvaFS pool. */
typedef struct { u32 data,frames,hz; u16 channels,depth; } Wave;
bool wave_header(const u8 *data,size_t available,size_t bytes,Wave *info);
bool wave_parse(const u8 *data,size_t bytes,Wave *info);
int wave_peak(const u8 *data,const Wave *info,u32 first,u32 last);
u32 wave_render(const u8 *data,const Wave *info,u64 *clock,int percent,i16 *out,u32 frames);
#endif
