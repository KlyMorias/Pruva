#pragma once
#include "wave.h"

enum { DECODE_ERROR=-1,DECODE_INDEX,DECODE_READY };
int decoder_open(int file,int format,Wave *stream);
int decoder_scan(Wave *stream);
int decoder_progress(void);
const u8 *decoder_window(u32 first,Wave *slice);
void decoder_close(void);
