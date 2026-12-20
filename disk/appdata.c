/* One contiguous record per package in the authenticated small-file pool.
 * The four-byte length uses previously reserved zero bytes. The root size
 * and all existing field offsets stay unchanged. A prefix lets us resize a
 * record atomically in RAM without ever exposing it as a normal file. */
#include "appdata_private.h"
#include <bearssl.h>

static u32 occupied(void){
    u32 v;memcpy(&v,prefs.app_bytes,4);return v;
}
void appdata_hash(const void *binary,size_t n,u8 id[32]){
    br_sha256_context hash;
    br_sha256_init(&hash);br_sha256_update(&hash,binary,n);br_sha256_out(&hash,id);
}
static const AppRecord *record(u32 pos){
    return (const AppRecord*)(fs_record_pool()+pos);
}
static const AppRecord *image_at(const u8 *data,u32 pos){
    return (const AppRecord*)(data+pos);
}
bool appdata_image_valid(const State *tree,const u8 *data,u32 *bytes){
    u32 n,pos=0;
    memcpy(&n,tree->settings.app_bytes,4);
    if(n>tree->used||n>APP_DATA_MAX*(PVA_STORE_SIZE+sizeof(AppRecord)))return false;
    int count=0;
    while(pos<n){
        if(++count>APP_DATA_MAX||n-pos<sizeof(AppRecord))return false;
        const AppRecord *a=image_at(data,pos);
        if(!a->length||a->length>PVA_STORE_SIZE||a->length>n-pos-sizeof *a||
           a->name[FS_NAME-1]||!valid_name(a->name))return false;
        for(u32 j=0;j<pos;j+=sizeof *a+image_at(data,j)->length)
            if(!memcmp(a->id,image_at(data,j)->id,32))return false;
        pos+=sizeof *a+a->length;
    }
    *bytes=n;
    return true;
}
bool appdata_valid(u32 *bytes){
    return appdata_image_valid(&state,fs_record_pool(),bytes);
}
/* Mounted records have been validated. All changes go through replace(). */
static u32 locate(const u8 *id,int index,int *count){
    u32 n=occupied(),pos=0;
    int i=0;
    while(pos<n){
        const AppRecord *a=record(pos);
        if(i==index||(id&&!memcmp(a->id,id,32)))break;
        i++;pos+=sizeof *a+a->length;
    }
    if(count)*count=i;
    return pos;
}
int appdata_count(void){
    int count;locate(NULL,-1,&count);return count;
}
bool appdata_info(int i,AppRecord *out){
    if(i<0||i>=APP_DATA_MAX||!out||fs_locked)return false;
    u32 pos=locate(NULL,i,NULL);
    if(pos>=occupied())return false;
    *out=*record(pos);return true;
}
u32 appdata_read(const u8 id[32],void *output){
    if(!id||fs_locked)return 0;
    u32 pos=locate(id,-1,NULL);
    if(pos>=occupied())return 0;
    const AppRecord *a=record(pos);
    if(output)memcpy(output,a+1,a->length);
    return a->length;
}
static bool replace(const u8 id[32],const char *name,const void *source,u32 bytes){
    if(!id||fs_locked||fs_failed||bytes>PVA_STORE_SIZE||!fs_record_pool())return false;
    u32 n=occupied();
    int index;
    u32 pos=locate(id,-1,&index);
    if(index>=APP_DATA_MAX||(pos==n&&!bytes))return false;
    u32 old=pos<n?(u32)sizeof(AppRecord)+record(pos)->length:0;
    u32 next=bytes?(u32)sizeof(AppRecord)+bytes:0;
    if(next>old&&next-old>FS_CAP-state.used)return false;
    AppRecord a={.length=bytes};
    if(bytes){
        if(!name||!valid_name(name)||!source)return false;
        memcpy(a.id,id,32);COPY(a.name,name);
        if(old==next&&!memcmp(record(pos),&a,sizeof a)&&!memcmp(record(pos)+1,source,bytes))return true;
    }
    u8 *pool=fs_record_pool();
    if(next!=old){
        memmove(pool+pos+next,pool+pos+old,state.used-pos-old);
        if(old>next)memset(pool+state.used-old+next,0,old-next);
        for(int j=FS_FIRST;j<FS_MAX;j++){
            Node *file=node(j);
            if(file&&file->len&&!fs_chunked(j))file->pos=file->pos+next-old;
        }
        state.used=state.used+next-old;
        n=n+next-old;memcpy(prefs.app_bytes,&n,4);
    }
    if(bytes){memcpy(pool+pos,&a,sizeof a);memcpy(pool+pos+sizeof a,source,bytes);}
    fs_change();
    return true;
}
bool appdata_write(const u8 id[32],const char *name,const void *source,u32 bytes){
    return bytes&&replace(id,name,source,bytes);
}
bool appdata_delete(const u8 id[32]){return replace(id,NULL,NULL,0);}
