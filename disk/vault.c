#include "vault.h"
#include <bearssl.h>

void secure_erase(void *p,size_t n){
    volatile u8 *d=p;
    while(n--)*d++=0;
}
bool secure_equal(const void *a,const void *b,size_t n){
    const u8 *x=a,*y=b;u32 diff=0;
    for(size_t i=0;i<n;i++)diff|=x[i]^y[i];
    return diff==0;
}
static struct {
    VaultKey output;
    br_hmac_key_context prf;
    u8 u[32];
    int round;
} work;

void derive_cancel(void){secure_erase(&work,sizeof work);}
static void round_hmac(const void *data,size_t n){
    br_hmac_context h;
    br_hmac_init(&h,&work.prf,32);
    br_hmac_update(&h,data,n);
    br_hmac_out(&h,work.u);
    secure_erase(&h,sizeof h);
}
bool derive_begin(const char *pass,const u8 *salt){
    derive_cancel();
    if(!pass||!*pass||strlen(pass)>=PASS_CAP)return false;
    if(salt)memcpy(work.output.salt,salt,16);
    else if(!hardware_entropy(work.output.salt,16))return false;
    br_hmac_key_init(&work.prf,&br_sha256_vtable,pass,strlen(pass));
    /* PBKDF2 block index 1, big-endian. One SHA-256 block is sufficient. */
    u8 first[20]={0};first[19]=1;
    memcpy(first,work.output.salt,16);round_hmac(first,sizeof first);
    memcpy(work.output.bytes,work.u,32);work.round=1;
    return true;
}
int derive_progress(void){return work.round*100/VAULT_ROUNDS;}
bool derive_step(void){
    if(!work.round)return false;
    int end=min(VAULT_ROUNDS,work.round+4096);
    for(;work.round<end;work.round++){
        round_hmac(work.u,sizeof work.u);
        for(int i=0;i<32;i++)work.output.bytes[i]^=work.u[i];
    }
    return work.round==VAULT_ROUNDS;
}
bool derive_finish(VaultKey *out){
    if(!out||work.round!=VAULT_ROUNDS)return false;
    *out=work.output;
    derive_cancel();return true;
}
bool vault_seal(const VaultKey *key,u8 nonce[12],u8 tag[16],void *data,size_t len,const void *aad,size_t aadlen){
    if(!hardware_entropy(nonce,12))return false;
    br_poly1305_ctmulq_run(key->bytes,nonce,data,len,aad,aadlen,tag,br_chacha20_ct_run,1);
    return true;
}
void vault_restore(const VaultKey *key,const u8 nonce[12],void *data,size_t len){
    /* Counter zero is reserved for the one-time Poly1305 key. */
    br_chacha20_ct_run(key->bytes,nonce,1,data,len);
}
bool vault_open(const VaultKey *key,const u8 nonce[12],const u8 tag[16],void *data,size_t len,const void *aad,size_t aadlen){
    u8 actual[16];
    br_poly1305_ctmulq_run(key->bytes,nonce,data,len,aad,aadlen,actual,br_chacha20_ct_run,0);
    bool ok=secure_equal(actual,tag,sizeof actual);
    secure_erase(actual,sizeof actual);
    if(!ok)secure_erase(data,len);
    return ok;
}
