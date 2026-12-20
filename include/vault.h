#ifndef PRUVA_VAULT_H
#define PRUVA_VAULT_H
#include "base.h"
/* PruvaFS 2: PBKDF2-HMAC-SHA256, 16 byte random salt, 32 byte key.
 * Each generation is an independent RFC 8439 ChaCha20-Poly1305 message.
 * Parameters are fixed by the version rather than controlled by a disk. */
enum { VAULT_ROUNDS=600000, PASS_CAP=97, PASS_MIN=12 };
typedef struct { u8 salt[16],bytes[32]; } VaultKey;
void secure_erase(void *p,size_t n);
bool secure_equal(const void *a,const void *b,size_t n);
bool hardware_entropy(void *dst,int bytes);
bool derive_begin(const char *pass,const u8 *salt);
int derive_progress(void);
bool derive_step(void);
bool derive_finish(VaultKey *out);
void derive_cancel(void);
bool vault_seal(const VaultKey *key,u8 nonce[12],u8 tag[16],void *data,size_t len,const void *aad,size_t aadlen);
void vault_restore(const VaultKey *key,const u8 nonce[12],void *data,size_t len);
bool vault_open(const VaultKey *key,const u8 nonce[12],const u8 tag[16],void *data,size_t len,const void *aad,size_t aadlen);
#endif
