/* Internal Pruva media worker ABI. A job gets one immutable file. The only
 * service available to it returns control to its owner. No handle, path or
 * kernel pointer appears in this packet. */
#pragma once
#include "pruva.h"
enum { CODEC_MP3=1,CODEC_FLAC=2 };
enum { CODEC_OPEN=1,CODEC_SCAN,CODEC_READ };
enum { CODEC_ERROR=0,CODEC_NEED,CODEC_MORE,CODEC_OK };
enum { CODEC_SERVICE=4,CODEC_BLOCK=65536,CODEC_SAMPLES=4096 };
typedef struct {
    uint32_t command,format,bytes,target;
    uint32_t status,offset,received,progress;
    uint32_t rate,channels,frames,count;
    int16_t samples[CODEC_SAMPLES*2];
    uint8_t input[CODEC_BLOCK];
    uint8_t arena[768*1024] __attribute__((aligned(64)));
} CodecPacket;
_Static_assert(sizeof(CodecPacket)<=sizeof(PvaSurface),"Worker output area");
