/* PruvaFS extended storage. A large file consists of immutable records
 * of at most 64 KiB plus a trailer. The active and previous root retain
 * their own payloads, even with a new file being written or a crash.
 * Copies reference the same data until either is modified. */
#include "store.h"
#include "filehash.h"
#include "io_private.h"
#include <bearssl.h>

typedef struct {
    u8 magic[8],volume[16],identity[16];
    u32 index,total,bytes,cipher;
    u8 reserved[424],nonce[12],tag[16];
    u32 crc;
} Record;
_Static_assert(sizeof(Record)==512,"PruvaStore trailer");
typedef struct {u8 block[FS_CHUNK]; Record trail;} Block;
static Block buffer ALIGN(4096);
static StoreTxn *pending_write;
static Span live[FS_MAX];
static const Extent *protected;
void store_protect(const Extent *staged){protected=staged;}
static int recent=-1,cached=-1;
static u32 recent_rev,recent_index,cached_rev;
static u8 *whole;
/* The 512-byte trailer occupies a private physical sector. Never let
 * a short write share a 4Kn sector with an existing committed object. */
bool store_idle(void){return !pending_write&&!protected;}
u32 store_stride(const Drive *d){return CHUNK_SECTORS-1+(d->logical_bytes==4096?8:1);}
static u64 capacity(const Drive *d){
    if(!d||!valid_plan(disk_plan(d))||d->sectors<STORE_MIN||active_profile>=d->profiles||d->profiles>plan_limit(disk_plan(d)))return 0;
    return (plan_end(disk_plan(d),d->profiles,active_profile)-plan_store(disk_plan(d),d->profiles,active_profile))/store_stride(d);
}
u64 fs_store_capacity(void){return capacity(volume)*FS_CHUNK;}
bool fs_chunked(int id){return id>=FS_FIRST&&id<FS_MAX&&state.objects[id].area.chunks;}
u64 fs_store_used(void){
    u64 sum=0;
    for(int i=FS_FIRST;i<FS_MAX;i++)if(fs_chunked(i)){
        Span s=state.objects[i].area;
        int k=FS_FIRST;for(;k<i;k++)if(state.objects[k].area.lba==s.lba)break;
        if(k==i)sum+=s.chunks;
    }
    return sum*FS_CHUNK;
}
u64 fs_used(void){return state.used+fs_store_used();}
u64 fs_capacity(void){return FS_CAP+fs_store_capacity();}
void fs_size(char *s,int cap,u64 n){
    if(n<1ull<<30)size_str(s,cap,n);
    else disk_capacity(s,cap,n/512);
}
void store_reset(void){
    store_cancel(pending_write);protected=NULL;
    memset(live,0,sizeof live);recent=cached=-1;
    if(whole)secure_erase(whole,FS_WHOLE+1);
    secure_erase(&buffer,sizeof buffer);
}
void store_snapshot(State *snapshot){
    memcpy(snapshot->previous,live,sizeof live);
}
void store_commit(void){
    for(int i=0;i<FS_MAX;i++)live[i]=state.objects[i].area;
}
static u64 end(const Drive *d,Span a){return a.lba+(u64)a.chunks*store_stride(d);}
static bool valid(const Drive *d,Span a){
    if(!a.chunks)return !a.lba;
    if(!d)return false;
    u64 base=plan_store(disk_plan(d),d->profiles,active_profile);
    if(a.reserved||a.lba<base||(a.lba-base)%store_stride(d))return false;
    u64 index=(a.lba-base)/store_stride(d),total=capacity(d);
    return index<total&&a.chunks<=total-index;
}
static bool overlap(const Drive *d,Span a,Span b){return a.lba<end(d,b)&&b.lba<end(d,a);}
bool store_validate(const Drive *d,const State *tree,bool portable){
    for(int i=0;i<FS_MAX;i++){
        const Extent *r=tree->objects+i;
        Span a=r->area;
        if(portable){
            /* In a backup lba holds a canonical file index. It is never
             * passed to a disk I/O routine, even on a validation failure. */
            if(a.reserved||(!a.chunks&&a.lba)||tree->previous[i].lba||
               tree->previous[i].chunks||tree->previous[i].reserved)return false;
        }else if(!valid(d,a)||!valid(d,tree->previous[i]))return false;
        if(!a.chunks)continue;
        const Node *n=tree->nodes+i;
        if(i<FS_FIRST||!regular_file(n->type)||n->type==NODE_NOTE||n->pos||!n->len||
           n->len>FS_FILE_LIMIT||a.chunks!=(n->len+FS_CHUNK-1)/FS_CHUNK||
           (n->len>FS_WHOLE&&!stream_file(n->type)))return false;
        if(portable){
            if(a.lba<FS_FIRST||a.lba>(u64)i||tree->nodes[a.lba].len!=n->len||
               memcmp(r,tree->objects+a.lba,sizeof *r))return false;
        }else for(int j=FS_FIRST;j<i;j++){
            const Extent *prev=tree->objects+j;
            if(prev->area.chunks&&overlap(d,a,prev->area)&&
               (tree->nodes[j].len!=n->len||memcmp(r,prev,sizeof *r)))return false;
        }
    }
    return true;
}
/* First fit over the union of the working tree, current committed tree
 * and previous committed tree. No free-list updates can tear on power loss. */
static bool reserve_at(Span *a,u32 n,u64 exact){
    *a=(Span){.lba=exact?exact:plan_store(disk_plan(volume),volume->profiles,active_profile),.chunks=n};
    while(valid(volume,*a)){
        u64 from=a->lba;
        if(pending_write&&overlap(volume,*a,pending_write->file.area))a->lba=end(volume,pending_write->file.area);
        for(int i=FS_FIRST;i<FS_MAX;i++){
            Span scan[]={state.objects[i].area,live[i],state.previous[i],protected?protected[i].area:(Span){0}};
            for(int j=0;j<COUNT(scan);j++)
                if(scan[j].chunks&&overlap(volume,*a,scan[j]))a->lba=end(volume,scan[j]);
        }
        if(a->lba==from)return true;
        if(exact)return false;
    }
    return false;
}
/* Largest stream that can be staged right now, excluding both
 * snapshots and any in-progress reservation. The caller must still
 * check fs_stream_write, as the volume can change while recording. */
u32 fs_max_stream(void){
    u64 chunks=capacity(volume);
    if(!chunks)return state.used<FS_CAP?FS_CAP-state.used-1:0;
    u32 lo=0,hi=chunks>FS_FILE_LIMIT/FS_CHUNK?FS_FILE_LIMIT/FS_CHUNK:chunks;
    Span area;
    while(lo<hi){
        u32 mid=lo+(hi-lo+1)/2;
        if(reserve_at(&area,mid,0))lo=mid;
        else hi=mid-1;
    }
    return lo?lo*FS_CHUNK:(u32)min(FS_CHUNK-1,max(0,FS_CAP-1-(int)state.used));
}
static void trailer(Record *r,const Extent *e,u32 index,u32 length,const VaultKey *key){
    memset(r,0,sizeof *r);
    memcpy(r->magic,"PRVOBJ01",8);
    profile_identity(r->volume,payload->uuid,active_profile);
    memcpy(r->identity,e->identity,16);
    r->index=index;r->total=length;
    r->bytes=min(FS_CHUNK,length-index*FS_CHUNK);
    r->cipher=key!=NULL;
}
static bool identity(Extent *ext,const VaultKey *key){
    if(key)return hardware_entropy(ext->identity,sizeof ext->identity);
    for(int i=0;i<16;i+=4){u32 v=random32();memcpy(ext->identity+i,&v,4);}
    return true;
}
static bool begin(StoreTxn *t,u32 bytes,bool background,u64 exact){
    if(!t||!volume||fs_failed||fs_locked||!bytes||bytes>FS_FILE_LIMIT||
       (background&&pending_write)||!disk_existing(volume,payload->uuid))return false;
    const VaultKey *key=fs_volume_key();
    if(fs_encrypted&&!key)return false;
    *t=(StoreTxn){.bytes=bytes,.owner=volume};
    if(!reserve_at(&t->file.area,(bytes+FS_CHUNK-1)/FS_CHUNK,exact)||!identity(&t->file,key)){
        t->owner=NULL;return false;
    }
    br_sha256_init(&t->hash);
    if(background)pending_write=t;
    return true;
}
bool store_begin(StoreTxn *t,u32 bytes,bool background){return begin(t,bytes,background,0);}
bool store_relocate(StoreTxn *t,u32 bytes,u64 lba){
    return lba&&protected&&begin(t,bytes,true,lba);
}
static bool transaction_valid(StoreTxn *t){
    return t&&volume&&volume==t->owner&&!t->failed&&!fs_failed&&!fs_locked&&
        valid(volume,t->file.area)&&t->file.area.chunks&&(!fs_encrypted||fs_volume_key());
}
bool store_advance(StoreTxn *t,FsReader read,void *context){
    if(!transaction_valid(t)||!read||t->index>=t->file.area.chunks)return false;
    t->failed=true;
    u32 i=t->index;
    if(i&&!(i%16)&&!disk_existing(volume,payload->uuid))return false;
    const VaultKey *key=fs_volume_key();
    if(t->replacement){
        if(!key)return false;
        key=t->replacement;
    }
    recent=-1;
    Record *r=&buffer.trail;
    u32 count=min(FS_CHUNK,t->bytes-i*FS_CHUNK);
    if(!read(context,buffer.block,count))return false;
    trailer(r,&t->file,i,t->bytes,key);
    br_sha256_update(&t->hash,buffer.block,r->bytes);
    memset(buffer.block+r->bytes,0,FS_CHUNK-r->bytes);
    if(key){
        if(!vault_seal(key,r->nonce,r->tag,buffer.block,FS_CHUNK,r,offsetof(Record,nonce)))return false;
    }else r->crc=crc32(&buffer,offsetof(Block,trail)+offsetof(Record,crc));
    u64 at=t->file.area.lba+(u64)store_stride(volume)*i;
    if(!volume_write(volume,at,CHUNK_SECTORS,&buffer)||!volume_verify(volume,at,CHUNK_SECTORS,&buffer))return false;
    t->index++;t->failed=false;
    return true;
}
void store_cancel(StoreTxn *t){
    if(t==pending_write)pending_write=NULL;
    if(t)secure_erase(t,sizeof *t);
}
bool store_finish(StoreTxn *t,Extent *out){
    bool ok=out&&transaction_valid(t)&&t->index==t->file.area.chunks&&
        disk_flush(volume)&&disk_existing(volume,payload->uuid);
    if(ok){
        br_sha256_out(&t->hash,t->file.digest);
        *out=t->file;
        logf_("PruvaStore: staged bytes=%u records=%u cipher=%d\n",t->bytes,t->file.area.chunks,fs_encrypted);
    }
    store_cancel(t);
    return ok;
}
bool store_write(int id,u32 bytes,FsReader read,void *context,Extent *out){
    StoreTxn t;
    if(!node(id)||id<FS_FIRST||!out||!read||!store_begin(&t,bytes,false))return false;
    while(t.index<t.file.area.chunks)if(!store_advance(&t,read,context)){
        store_cancel(&t);return false;
    }
    return store_finish(&t,out);
}
static bool fetch(int id,u32 index){
    if(!fs_chunked(id)||!node(id)||!volume||fs_locked)return false;
    Extent *e=state.objects+id;
    if(!valid(volume,e->area)||index>=e->area.chunks)return false;
    if(recent==id&&recent_rev==file_revision[id]&&recent_index==index)return true;
    recent=-1;
    u64 at=e->area.lba+(u64)index*store_stride(volume);
    if(!disk_read(volume,at,CHUNK_SECTORS,&buffer))return false;
    Record should,*r=&buffer.trail;
    const VaultKey *key=fs_volume_key();
    if(fs_encrypted&&!key)return false;
    trailer(&should,e,index,node(id)->len,key);
    if(memcmp(r,&should,offsetof(Record,nonce)))return false;
    if(key){
        if(!vault_open(key,r->nonce,r->tag,buffer.block,FS_CHUNK,r,offsetof(Record,nonce)))return false;
    }else if(crc32(&buffer,offsetof(Block,trail)+offsetof(Record,crc))!=r->crc)return false;
    recent=id;recent_rev=file_revision[id];recent_index=index;
    return true;
}
bool store_read(int id,u32 pos,u8 *out,u32 n){
    if(!node(id)||!fs_chunked(id)||!out||pos>node(id)->len||n>node(id)->len-pos)return false;
    while(n){
        u32 offset=pos%FS_CHUNK,count=min(n,FS_CHUNK-offset);
        if(!fetch(id,pos/FS_CHUNK))return false;
        memcpy(out,buffer.block+offset,count);out+=count;pos+=count;n-=count;
    }
    return true;
}
u8 *store_stage(void){
    if(!whole)whole=alloc(FS_WHOLE+1,4096);
    cached=-1;
    return whole;
}
const u8 *store_all(int id){
    if(!node(id)||node(id)->len>FS_WHOLE||!fs_chunked(id))return NULL;
    if(cached==id&&cached_rev==file_revision[id])return whole;
    u8 *p=store_stage();
    if(!store_read(id,0,p,node(id)->len))return NULL;
    p[node(id)->len]=0;cached=id;cached_rev=file_revision[id];
    return p;
}
bool filehash_start(FileHash *h,int id){
    Node *n=node(id);
    if(!h||!n||folder(id)||id<FS_FIRST)return false;
    *h=(FileHash){.file=id,.generation=file_revision[id],.total=n->len};
    recent=-1;
    br_sha256_init(&h->sha);
    return true;
}
void filehash_step(FileHash *h){
    if(!h||h->complete||h->error)return;
    int id=h->file;
    if(!node(id)||h->generation!=file_revision[id]||node(id)->len!=h->total||h->position>h->total){
        h->error=true;return;
    }
    u32 n=min(h->total-h->position,FS_CHUNK);
    const u8 *data;
    if(fs_chunked(id)){
        if(!fetch(id,h->position/FS_CHUNK)){h->error=true;return;}
        data=buffer.block;
    }else data=fs_data(id)+h->position;
    br_sha256_update(&h->sha,data,n);
    h->position+=n;
    if(h->position==h->total){
        br_sha256_out(&h->sha,h->digest);
        h->error=fs_chunked(id)&&!secure_equal(h->digest,state.objects[id].digest,32);
        h->complete=!h->error;
    }
}
void digest_text(const u8 bytes[32],char text[65]){
    const char *digits="0123456789abcdef";
    for(int i=0;i<32;i++){
        text[i*2]=digits[bytes[i]>>4];text[i*2+1]=digits[bytes[i]&15];
    }
    text[64]=0;
}
bool fs_fingerprint(int id,u8 digest[32]){
    FileHash h;
    if(!digest||!filehash_start(&h,id))return false;
    while(!h.complete&&!h.error)filehash_step(&h);
    if(h.error)return false;
    memcpy(digest,h.digest,32);
    return true;
}
