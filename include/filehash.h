#pragma once
#include "fs.h"
#include <bearssl.h>
typedef struct {
    int file;
    u32 generation,position,total;
    br_sha256_context sha;
    u8 digest[32];
    bool complete,error;
} FileHash;
bool filehash_start(FileHash *h,int id);
void filehash_step(FileHash *h);
void digest_text(const u8 bytes[32],char text[65]);
