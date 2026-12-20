#pragma once
#include "base.h"

/* A caller supplies a byte reader and a sequential consumer. The decoder
 * never seeks and its history uses at most 32 KiB, even for large images. */
typedef int (*ReadByte)(void *source);
typedef bool (*WriteBlock)(void *destination,const u8 *block,u32 n);
bool zlib_stream(ReadByte read,void *input,WriteBlock write,void *output,u32 expected);
/* Buffers sized by an upper bound, with integrity and length checks. */
bool zlib_unpack(const u8 *src,u32 bytes,u8 *out,u32 capacity,u32 *written);
u32 zlib_pack(const u8 *src,u32 bytes,u8 *out,u32 capacity);
bool gunzip(const u8 *src,u32 n,u8 *out,u32 capacity,u32 *written);
bool inflate_raw(const u8 *source,u32 bytes,u8 *output,u32 expected);
/* A raw RFC 1951 stream. Zero means no result fitted in output. */
u32 deflate_raw(const u8 *source,u32 bytes,u8 *output,u32 capacity);
