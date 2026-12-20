#pragma once
#include "base.h"
void sound_init(void);
void sound_play(int hz,int milliseconds);
void sound_tick(void);
void sound_quiet(void);
const char *sound_name(void);
/* PCM source is only called synchronously from the desktop event loop. */
typedef bool (*PcmSource)(i16 *stereo,int frames);
bool sound_pcm_ready(void);
bool sound_stream(PcmSource source);
bool sound_video(PcmSource source);
u32 sound_queued(void);
/* Capture is physically stopped between sessions. The writer receives
 * complete periods of 48 kHz, signed, interleaved stereo only. */
enum { CAPTURE_FRAMES=2048 };
const char *sound_input_name(void);
bool sound_record_begin(void);
int sound_record_read(i16 *stereo);
bool sound_record_end(void);
