/* PruvaFS v1 (plain) and v2 (password-protected). Each profile uses its own partition.
 * Two independent generations live on a private GPT partition. We never
 * overwrite the last committed generation while saving a new one. */
#include "fs.h"
#include "io_private.h"
#include "input.h"
#include "store.h"
#include "appdata_private.h"
#include "backup_private.h"
#include "password.h"
#include "agenda.h"
enum { BANK=DATA_SECTORS/2 };
typedef struct {
    char signature[8];u32 version,root_len;
    u64 generation;u8 guid[16];u32 length,root_crc,pool_crc,header_crc;
    u8 salt[16],nonce[12];
    u32 rounds;
    u8 us,cipher,reserved[406],tag[16];
} Header;
_Static_assert(sizeof(Header)==512,"volume header");
_Static_assert(MAX_UNIT+ROOT_N+FS_CAP/512<=BANK,"volume capacity");
State state;
u32 file_revision[FS_MAX];
Drive *volume;
int volume_slot=-1;
u64 fs_generation;
bool fs_failed,fs_recovered,fs_dirty;
static u8 *pool,*staged;
u8 *fs_record_pool(void){return pool;}
static u8 *root_buf;
static Drive *pending,*machine;
unsigned active_profile;
bool profile_picker;
void profile_identity(u8 out[16],const u8 uuid[16],unsigned index){
    memcpy(out,uuid,16);
    out[15]^=index*17;
}
unsigned profile_count(void){return machine?machine->profiles:0;}
static VaultKey session_key;
bool fs_locked,fs_encrypted;
u8 fs_salt[16];
static u8 volume_id[16];
static u64 save_at;
static const char *defaults[]={"Ana Klasör","Belgeler","Resimler","Müzik","Masaüstü","Çöp Kutusu","Pruva","Gece"};
static int padded(u32 n){return (n+511)/512;}

void fs_change(void){
    fs_dirty=true;save_at=millis()+900;
}
static void initial_tree(State *root,u8 *data){
    memset(root,0,sizeof *root);
    root->settings=(Preferences){.name="Misafir",.timezone=180,.speed=10,.light=100,.show_desktop=1};
    for(int i=0;i<FS_FIRST;i++){
        Node *n=root->nodes+i;COPY(n->name,defaults[i]);
        n->type=i<6?NODE_FOLDER:NODE_WALL;n->flags=1;
        if(i>=6){n->parent=FS_PICTURES;n->tag=i-6;}
    }
    const char *s="Pruva’ya hoş geldin!\n\nBu dosyayı düzenleyebilir, adını değiştirebilir veya yeni bir not oluşturabilirsin.\n\nCtrl + S     Kaydet\nCtrl + N     Yeni not\nCtrl + Z     Geri al\n\nDosyaların diskte kalması için Pruva’yı boş bir diske kur. Deneme oturumunda bilgiler yalnızca bellekte tutulur.";
    Node *first=root->nodes+FS_FIRST;
    COPY(first->name,"İlk notum.txt");first->type=NODE_NOTE;first->parent=FS_DOCS;
    first->len=strlen(s);first->modified=get_date(root->settings.timezone);
    root->used=first->len+1;
    memcpy(data,s,root->used);
}
static void fresh(void){
    initial_tree(&state,pool);fs_dirty=false;
}
static u32 header_crc2(const Header *h){
    Header copy=*h;copy.header_crc=0;
    return crc32(&copy,sizeof copy);
}
static bool check_header(const Header *h,const u8 *id,bool encrypted){
    if(h->root_len!=sizeof(State)||memcmp(h->guid,id,16)||!h->generation||
       h->generation==~0ull||h->length>FS_CAP)return false;
    if(encrypted)return !memcmp(h->signature,"PRUVAFS2",8)&&h->version==2&&
        h->rounds==VAULT_ROUNDS&&h->cipher==1&&h->header_crc==header_crc2(h);
    return !memcmp(h->signature,"PRUVAFS1",8)&&h->version==1&&
        h->header_crc==crc32(h,offsetof(Header,header_crc));
}
static int read_headers(Drive *d,const u8 *id,unsigned profile,bool encrypted,Header *h,bool ok[2]){
    if(!d||profile>=d->profiles)return -1;
    u64 at=plan_data(disk_plan(d),d->profiles,profile);
    u8 guid[16];profile_identity(guid,id,profile);
    for(int i=0;i<2;i++)ok[i]=disk_read(d,at+i*BANK,1,h+i)&&check_header(h+i,guid,encrypted);
    if(!ok[0]&&!ok[1])return -1;
    return ok[1]&&(!ok[0]||h[1].generation>h[0].generation);
}
const VaultKey *fs_volume_key(void){
    return volume&&fs_encrypted&&!fs_locked?&session_key:NULL;
}
enum ProfileStatus profile_status(unsigned index){
    if(!machine||index>=machine->profiles)return PROFILE_MISSING;
    bool encrypted=index>0||payload->installed==2;
    Header h[2];bool ok[2];
    if(read_headers(machine,payload->uuid,index,encrypted,h,ok)>=0)
        return encrypted?PROFILE_LOCKED:PROFILE_OPEN;
    if(!index)return PROFILE_DAMAGED;
    u64 at=plan_data(disk_plan(machine),machine->profiles,index);
    return disk_empty_range(machine,at,1)&&disk_empty_range(machine,at+BANK,1)?PROFILE_FREE:PROFILE_DAMAGED;
}
static bool start_profile(unsigned index){
    if(volume||!machine||index>=machine->profiles||!disk_existing(machine,payload->uuid))return false;
    if(index||payload->installed==2){
        Header h[2];bool ok[2];
        int slot=read_headers(machine,payload->uuid,index,true,h,ok);
        if(slot<0)return false;
        active_profile=index;fresh();prefs.us=h[slot].us==1;
        memcpy(fs_salt,h[slot].salt,16);
        pending=machine;fs_locked=fs_encrypted=true;profile_picker=false;
        logf_("PruvaFS: locked (encrypted) profile=%u\n",index+1);return true;
    }
    active_profile=0;
    if(payload->installed!=1||!fs_mount(machine,payload->uuid))return false;
    fs_locked=false;profile_picker=false;
    return true;
}
bool profile_select(unsigned index){
    if(!profile_picker||volume)return false;
    if(!start_profile(index)){fresh();return false;}
    logf_("Profiles: selected=%u\n",index+1);return true;
}
bool profile_return(void){
    if(volume||!fs_locked||!fs_encrypted||!pending||profile_count()<2)return false;
    secure_erase(fs_salt,sizeof fs_salt);
    pending=NULL;profile_picker=true;fs_encrypted=false;active_profile=0;fresh();
    return true;
}
void fs_init(void){
    store_reset();staged=NULL;machine=NULL;active_profile=0;profile_picker=false;
    for(int i=0;i<FS_MAX;i++)file_revision[i]++;
    if(!pool){root_buf=alloc(FS_CAP+ROOT_N*512,4096);pool=root_buf+ROOT_N*512;}
    secure_erase(&session_key,sizeof session_key);
    memset(fs_salt,0,sizeof fs_salt);
    fs_locked=false;fs_encrypted=false;pending=NULL;
    volume=NULL;fs_failed=false;fs_recovered=false;fs_generation=0;volume_slot=-1;
    if(payload->installed){
        Drive *found=NULL;
        for(int i=0;i<drive_count;i++)if(disk_existing(&drives[i],payload->uuid)){
            if(found){found=NULL;break;}found=drives+i;
        }
        machine=found;
        if(found&&found->profiles>1){
            for(unsigned i=1;i<found->profiles;i++)if(profile_status(i)!=PROFILE_FREE){
                fresh();profile_picker=true;fs_locked=true;
                logf_("Profiles: choose from %u slots\n",found->profiles);return;
            }
        }
        if(found&&start_profile(0))return;
        fs_failed=true;
    }
    fresh();
    logf_("PruvaFS: RAM session%s\n",fs_failed?" (disk not mounted)":"");
}
static bool read_generation(Drive *d,int slot,const Header *h,const VaultKey *key,u8 *root){
    u8 *data=root+ROOT_N*512;
    u64 at=plan_data(disk_plan(d),d->profiles,active_profile)+slot*BANK;
    if(key&&memcmp(key->salt,h->salt,16))return false;
    if(!disk_read(d,at+disk_plan(d).unit,ROOT_N,root))return false;
    int sectors=padded(h->length);
    if(sectors&&!disk_read(d,at+disk_plan(d).unit+ROOT_N,sectors,data))return false;
    if(key){
        Header copy=*h;copy.header_crc=0;
        if(!vault_open(key,h->nonce,h->tag,root,(ROOT_N+sectors)*512,
            &copy,offsetof(Header,tag)))return false;
    }else if(crc32(root,sizeof(State))!=h->root_crc||crc32(data,h->length)!=h->pool_crc)return false;
    const State *saved=(const State *)root;
    return saved->used==h->length&&fs_image_valid(d,saved,data,false);
}
/* Check the mounted generation on disk without replacing the live tree
 * or using its cached copy. A failed check must never trigger a save. */
bool fs_check_committed(void){
    if(!volume||fs_dirty||fs_failed||fs_locked||volume_slot<0||volume_slot>1||
       !disk_existing(volume,volume_id))return false;
    Header h;
    u8 id[16];profile_identity(id,volume_id,active_profile);
    u64 at=plan_data(disk_plan(volume),volume->profiles,active_profile)+volume_slot*BANK;
    if(!disk_read(volume,at,1,&h)||!check_header(&h,id,fs_encrypted)||
       h.generation!=fs_generation||h.length!=state.used)return false;
    size_t bytes=(ROOT_N+padded(h.length))*512;
    u8 *scratch=page_acquire(bytes);
    if(!scratch)return false;
    bool ok=read_generation(volume,volume_slot,&h,fs_volume_key(),scratch)&&
        !memcmp(scratch,&state,sizeof state)&&!memcmp(scratch+ROOT_N*512,pool,state.used);
    secure_erase(scratch,bytes);page_release(scratch);
    return ok;
}
static bool mount_with_key(Drive *d,const u8 uuid[16],const VaultKey *key){
    Header h[2]={0};bool ok[2]={0};
    int first=read_headers(d,uuid,active_profile,key!=NULL,h,ok);
    if(first<0)return false;
    for(int tries=0;tries<2;tries++){
        int i=first^tries;
        if(!ok[i]||!read_generation(d,i,&h[i],key,root_buf))continue;
        memcpy(&state,root_buf,sizeof state);
        memcpy(volume_id,uuid,16);volume=d;volume_slot=i;fs_generation=h[i].generation;
        fs_recovered=tries||!ok[i^1];fs_failed=false;fs_dirty=false;
        if(key){session_key=*key;fs_encrypted=true;fs_locked=false;pending=NULL;}
        store_commit();
        if(fs_store_capacity())logf_("PruvaStore: capacity=%lu records=%lu\n",fs_store_capacity(),fs_store_capacity()/FS_CHUNK);
        logf_("PruvaFS: mounted slot=%d generation=%lu used=%u recovered=%d\n",i,fs_generation,state.used,fs_recovered);
        return true;
    }
    return false;
}
bool fs_mount(Drive *d,const u8 uuid[16]){
    if(fs_encrypted||payload->installed==2)return false;
    return mount_with_key(d,uuid,NULL);
}
bool fs_unlock(const VaultKey *key){
    if(!fs_encrypted||!key)return false;
    if(!fs_locked)return volume&&secure_equal(&session_key,key,sizeof *key);
    if(!pending||!disk_existing(pending,payload->uuid))return false;
    bool us=prefs.us;
    if(mount_with_key(pending,payload->uuid,key))return true;
    fresh();prefs.us=us;return false;
}
static bool commit_data(Drive *d,const u8 *id,int slot,u64 generation,const VaultKey *key,const State *tree,u8 *root,unsigned index){
    if(!d||index>=(d->profiles?d->profiles:1)||index>=PROFILE_MAX||slot<0||slot>1)return false;
    u8 *data=root+ROOT_N*512;
    if(!fs_image_valid(d,tree,data,false)||!generation||generation==~0ull)return false;
    Header h={.signature="PRUVAFS1",.version=1,.root_len=sizeof(State),.generation=generation,.length=tree->used};
    profile_identity(h.guid,id,index);
    if(root!=(const u8*)tree)memcpy(root,tree,sizeof *tree);
    memset(root+sizeof *tree,0,ROOT_N*512-sizeof *tree);
    if(index==active_profile)store_snapshot((State*)root);
    int sectors=padded(tree->used),total=(ROOT_N+sectors)*512;
    memset(data+tree->used,0,sectors*512-tree->used);
    if(key){
        h.signature[7]='2';h.version=2;h.rounds=VAULT_ROUNDS;h.cipher=1;h.us=tree->settings.us;
        memcpy(h.salt,key->salt,16);
        if(!vault_seal(key,h.nonce,h.tag,root,total,&h,offsetof(Header,tag)))return false;
        h.header_crc=header_crc2(&h);
    }else{
        h.root_crc=crc32(root,sizeof(State));h.pool_crc=crc32(data,tree->used);
        h.header_crc=crc32(&h,offsetof(Header,header_crc));
    }
    const u64 at=plan_data(disk_plan(d),d->profiles,index)+slot*BANK;
    /* Publish the header only after the entire body reached the device.
     * This path is synchronous. Restore the in-memory plaintext before
     * returning to applications on every exit, including I/O failures. */
    bool success=volume_write(d,at+disk_plan(d).unit,ROOT_N,root)&&
       (!sectors||volume_write(d,at+disk_plan(d).unit+ROOT_N,sectors,data))&&disk_flush(d)&&
       volume_verify(d,at+disk_plan(d).unit,ROOT_N,root)&&
       (!sectors||volume_verify(d,at+disk_plan(d).unit+ROOT_N,sectors,data))&&
       volume_write(d,at,1,&h)&&disk_flush(d)&&volume_verify(d,at,1,&h);
    if(key)vault_restore(key,h.nonce,root,total);
    return success;
}
static bool commit(Drive *d,const u8 *id,int slot,u64 generation,const VaultKey *key){
    return commit_data(d,id,slot,generation,key,&state,root_buf,active_profile);
}
/* The active root stays intact while importing. The new image is only
 * published after all object writes, checks, and the final flush succeed.
 * The caller keeps the desktop suspended and restarts on success. */
bool fs_restore_image(u8 *image){
    const State *tree=(const State*)image;
    if(!image||fs_locked||!volume||fs_dirty||fs_failed||
       !disk_existing(volume,volume_id))return false;
    if(!commit_data(volume,volume_id,volume_slot^1,fs_generation+1,fs_volume_key(),tree,image,active_profile))return false;
    store_reset();
    memcpy(&state,image,sizeof state);
    memcpy(pool,image+ROOT_N*512,state.used);
    staged=NULL;store_commit();
    for(int i=0;i<FS_MAX;i++)file_revision[i]++;
    volume_slot^=1;fs_generation++;fs_recovered=false;
    logf_("PruvaFS: restored generation=%lu used=%u\n",fs_generation,state.used);
    return true;
}
/* Only the primary session may initialise a reserved empty partition.
 * Never seed it from the open desktop. Its data, keys, previous extents,
 * bookmarks and application records must remain private. */
bool profile_create(unsigned index,const char *name,const VaultKey *key,bool confirmed){
    if(!confirmed||!volume||machine!=volume||active_profile||fs_failed||fs_locked||
       !index||index>=profile_count()||!key||!valid_name(name)||strlen(name)>=sizeof prefs.name||
       !disk_existing(volume,volume_id)||profile_status(index)!=PROFILE_FREE)return false;
    u64 at=plan_data(disk_plan(volume),volume->profiles,index);
    if(!disk_empty_range(volume,at,DATA_SECTORS)||!disk_existing(volume,volume_id))return false;
    size_t bytes=ROOT_N*512+4096;
    u8 *scratch=page_acquire(bytes);
    if(!scratch)return false;
    State *root=(State*)scratch;
    initial_tree(root,scratch+ROOT_N*512);
    COPY(root->settings.name,name);
    root->settings.us=prefs.us;
    root->settings.timezone=prefs.timezone;
    root->settings.screen_scale=prefs.screen_scale;
    root->settings.ethernet.mode=prefs.ethernet.mode==ETH_DHCP?ETH_DHCP:ETH_OFF;
    bool ok=commit_data(volume,volume_id,0,1,key,root,scratch,index);
    bool mirrored=ok&&disk_existing(volume,volume_id)&&commit_data(volume,volume_id,1,2,key,root,scratch,index);
    secure_erase(scratch,bytes);page_release(scratch);
    if(ok)logf_("Profiles: created=%u snapshots=%d\n",index+1,1+mirrored);
    return ok;
}
/* A new password becomes active only after the replacement root has
 * reached the other bank and passed read-back. Retain the old root and
 * every previous extent throughout staging. Refresh the second copy only
 * after switching the live session to the verified new key. */
int fs_switch_password(State *next,const VaultKey *key){
    if(!next||!key||!volume||fs_failed||fs_dirty||fs_locked||!fs_encrypted||
       !memcmp(session_key.salt,key->salt,sizeof key->salt)||
       !disk_existing(volume,volume_id))return PW_ABORTED;
    if(!commit_data(volume,volume_id,volume_slot^1,fs_generation+1,key,next,root_buf,active_profile))
        return PW_RESTART;
    store_reset();
    state=*next;store_snapshot(&state);store_commit();
    session_key=*key;
    memcpy(fs_salt,key->salt,sizeof fs_salt);
    volume_slot^=1;fs_generation++;fs_dirty=true;
    logf_("Password: replaced generation=%lu\n",fs_generation);
    return fs_save()?PW_DONE:PW_MIRROR;
}
bool fs_seed_key(Drive *d,const u8 uuid[16],Preferences setup,const VaultKey *key){
    Preferences old=prefs;memcpy(setup.app_bytes,prefs.app_bytes,4);
    memcpy(setup.event_rule,prefs.event_rule,sizeof prefs.event_rule);prefs=setup;
    bool ok=commit(d,uuid,0,1,key)&&commit(d,uuid,1,2,key);
    prefs=old;return ok;
}
bool fs_seed(Drive *d,const u8 uuid[16],Preferences setup){
    return fs_seed_key(d,uuid,setup,NULL);
}
bool fs_save(void){
    if(!volume)return !fs_failed;
    if(!fs_dirty)return true;
    if(!disk_existing(volume,volume_id)||!commit(volume,volume_id,volume_slot^1,fs_generation+1,fs_encrypted?&session_key:NULL)){
        fs_failed=true;save_at=millis()+30000;logf_("PruvaFS: write failed, retaining previous snapshot\n");return false;
    }
    store_snapshot(&state);store_commit();
    volume_slot^=1;fs_generation++;fs_dirty=false;fs_failed=false;fs_recovered=false;
    logf_("PruvaFS: saved generation=%lu used=%u\n",fs_generation,state.used);return true;
}
void fs_auto(void){if(volume&&fs_dirty&&millis()>=save_at)fs_save();}

Node *node(int i){return i>=0&&i<FS_MAX&&state.nodes[i].type?state.nodes+i:NULL;}
bool folder(int id){Node *n=node(id);return n&&n->type==NODE_FOLDER;}
bool valid_name(const char *s){
    if(!s||!*s||strlen(s)>=FS_NAME||!strcmp(s,".")||!strcmp(s,"..")||s[0]==' '||s[strlen(s)-1]==' ')return false;
    while(*s){u32 c=utf8_next(&s);if(c<32||c==127||c==0xfffd||c=='/'||c==92)return false;}
    return true;
}
bool fs_child(int root,int id){
    for(int n=0;n<FS_MAX && id>0;n++){
        if(id==root)return true;
        Node *f=node(id);if(!f)return false;id=f->parent;
    }
    return id==root;
}
const u8 *fs_data(int id){
    if(fs_chunked(id))return store_all(id);
    Node *n=node(id);return n&&n->len?pool+n->pos:(const u8*)"";
}
bool fs_read_at(int id,u32 pos,void *data,u32 n){
    Node *f=node(id);
    if(!f||!data||pos>f->len||n>f->len-pos)return false;
    if(fs_chunked(id))return store_read(id,pos,data,n);
    if(n)memcpy(data,pool+f->pos+pos,n);
    return true;
}
int fs_find(int parent,const char *name){
    for(int i=1;i<FS_MAX;i++){
        Node *n=node(i);if(n&&n->parent==parent&&!strcmp(n->name,name))return i;
    }
    return -1;
}
/* Paths use the same rules in Files and Terminal. Prefer an exact spelling.
 * A folded match is safe only when it is unique within the directory. */
int fs_lookup(int parent,const char *name){
    if(!name||!folder(parent))return -1;
    int exact=fs_find(parent,name);
    if(exact>=0)return exact;
    int found=-1;
    for(int i=1;i<FS_MAX;i++){
        Node *n=node(i);
        if(n&&n->parent==parent&&search_match(n->name,name)&&search_match(name,n->name)){
            if(found>=0)return -1;
            found=i;
        }
    }
    return found;
}
int fs_resolve(int base,const char *s){
    if(!s)return -1;
    int current=*s=='/'?FS_ROOT:base;
    if(!folder(current))return -1;
    while(*s){
        while(*s=='/')s++;
        if(!*s)break;
        if(!folder(current))return -1;
        char part[FS_NAME];
        int i=0;
        while(*s&&*s!='/'){
            if(i>=FS_NAME-1)return -1;
            part[i++]=*s++;
        }
        part[i]=0;
        if(!strcmp(part,".."))current=node(current)->parent;
        else if(strcmp(part,"."))current=fs_lookup(current,part);
        if(current<0||(*s=='/'&&!folder(current)))return -1;
    }
    return current;
}
bool fs_path(int id,char *text,int capacity){
    if(!text||capacity<1)return false;
    *text=0;
    if(capacity<2||!node(id))return false;
    int chain[FS_MAX],n=0,len=1;
    for(;id;id=node(id)->parent){
        if(n>=FS_MAX||!node(id))return false;
        chain[n++]=id;
    }
    text[0]='/';
    while(n){
        const char *s=node(chain[--n])->name;
        int k=strlen(s);
        if(k+(n>0)>=capacity-len){*text=0;return false;}
        memcpy(text+len,s,k);len+=k;
        if(n)text[len++]='/';
    }
    text[len]=0;return true;
}
int fs_count(int parent){
    int k=0;
    for(int i=1;i<FS_MAX;i++){
        Node *n=node(i);if(n&&n->parent==parent&&i!=FS_TRASH)k++;
    }
    return k;
}
bool fs_move(int id,int parent){
    Node *n=node(id);
    if(!n||id<FS_FIRST||!folder(parent)||fs_child(id,parent)||fs_child(FS_TRASH,parent)||fs_find(parent,n->name)>=0)return false;
    n->parent=parent;n->origin=0;fs_change();return true;
}
bool fs_rename(int id,const char *name){
    Node *n=node(id);if(!n||id<FS_FIRST||!valid_name(name))return false;
    int exists=fs_find(n->parent,name);
    if(exists!=-1&&exists!=id)return false;
    COPY(n->name,name);fs_change();return true;
}
int fs_create(int parent,int type,const char *name){
    if(!folder(parent)||fs_child(FS_TRASH,parent)||!valid_name(name)||fs_find(parent,name)!=-1||
       (type!=NODE_FOLDER&&!regular_file(type)))return -1;
    for(int i=FS_FIRST;i<FS_MAX;i++)if(!node(i)){
        Node *n=&state.nodes[i];memset(n,0,sizeof *n);COPY(n->name,name);
        file_revision[i]++;n->parent=parent;n->type=type;n->modified=get_date(prefs.timezone);fs_change();return i;
    }
    return -1;
}
int fs_unique(int parent,int type,const char *prefix,const char *suffix){
    char name[FS_NAME];
    for(int i=1;i<=FS_MAX;i++){
        if(i==1)FMT(name,"%s%s",prefix,suffix);
        else FMT(name,"%s %d%s",prefix,i,suffix);
        if(fs_find(parent,name)<0)return fs_create(parent,type,name);
    }
    return -1;
}
static void release(Node *n){
    if(!n->len)return;
    int id=n-state.nodes;
    if(fs_chunked(id)){
        state.objects[id]=(Extent){0};n->len=n->pos=0;return;
    }
    u32 count=n->len+1,end=n->pos+count;
    memmove(pool+n->pos,pool+end,state.used-end);state.used-=count;
    for(int j=FS_FIRST;j<FS_MAX;j++){
        Node *m=node(j);
        if(m&&m->len&&!fs_chunked(j)&&m->pos>=end)m->pos-=count;
    }
    n->pos=n->len=0;
}
/* Use only synchronously for filling a newly created file. The pointer
 * becomes invalid at the next filesystem mutation or mount. */
u8 *fs_reserve_empty(int id,u32 bytes){
    Node *n=node(id);
    if(id<FS_FIRST||!n||n->type==NODE_FOLDER||n->len||!bytes||
        bytes>=FS_CAP||bytes+1>FS_CAP-state.used)return NULL;
    file_revision[id]++;n->pos=state.used;n->len=bytes;state.used+=bytes+1;
    memset(pool+n->pos,0,bytes+1);
    fs_change();
    return pool+n->pos;
}
/* Receive an entire file into unused space. Only the single synchronous
 * importer may hold this pointer, until its next pool mutation. Invalid
 * content stays outside state.used and is never included in a snapshot. */
u8 *fs_staging(u32 bytes){
    if(!pool||bytes>=FS_CAP)return NULL;
    if(bytes<=FS_WHOLE&&fs_store_capacity()&&bytes>=FS_CHUNK)return staged=store_stage();
    if(bytes+1>FS_CAP-state.used)return NULL;
    return staged=pool+state.used;
}
bool fs_publish_staged(int id,u32 bytes){
    Node *n=node(id);
    if(!n||id<FS_FIRST||n->type==NODE_FOLDER||n->len||!staged||bytes>=FS_CAP)return false;
    u8 *p=staged;staged=NULL;
    if(!bytes)return true;
    if(p!=pool+state.used)return fs_write(id,p,bytes);
    if(bytes+1>FS_CAP-state.used)return false;
    n->pos=state.used;n->len=bytes;state.used+=bytes;
    pool[state.used++]=0;file_revision[id]++;fs_change();return true;
}
bool fs_stream_write(int id,u32 bytes,FsReader read,void *ctx){
    Node *n=node(id);Extent e;
    if(!n||id<FS_FIRST||n->type==NODE_FOLDER||n->type==NODE_NOTE||!bytes||bytes>FS_FILE_LIMIT||
       (bytes>FS_WHOLE&&!stream_file(n->type)))return false;
    if(!store_write(id,bytes,read,ctx,&e))return false;
    return fs_adopt(id,bytes,&e);
}
bool fs_adopt(int id,u32 bytes,const Extent *e){
    Node *n=node(id);
    if(!n||id<FS_FIRST||n->type==NODE_FOLDER||n->type==NODE_NOTE||!e||!bytes||
       bytes>FS_FILE_LIMIT||e->area.chunks!=(bytes+FS_CHUNK-1)/FS_CHUNK||
       (bytes>FS_WHOLE&&!stream_file(n->type)))return false;
    release(n);state.objects[id]=*e;
    n->len=bytes;n->pos=0;n->modified=get_date(prefs.timezone);file_revision[id]++;
    fs_change();return true;
}
static bool memory_source(void *p,u8 *to,u32 count){
    const u8 **src=p;
    memcpy(to,*src,count);*src+=count;
    return true;
}
bool fs_write(int i,const void *data,u32 length){
    Node *n=node(i);
    if(!n||i<FS_FIRST||n->type==NODE_FOLDER||(!data&&length))return false;
    if(fs_store_capacity()&&n->type!=NODE_NOTE&&length>=FS_CHUNK){
        const u8 *source=data;return fs_stream_write(i,length,memory_source,&source);
    }
    if(length>=FS_CAP)return false;
    u32 old=n->len&&!fs_chunked(i)?n->len+1:0;
    if(length&&state.used-old+length+1>FS_CAP)return false;
    if(!fs_chunked(i)&&n->len==length&&(!length||!memcmp(data,fs_data(i),length)))return true;
    /* A copy originating in another file may move when n is released. */
    const u8 *p=data;
    if((u64)p>=(u64)pool && (u64)p<(u64)(pool+FS_CAP)){
        if((u64)p+length>(u64)pool+state.used)return false;
        if(old&&p>=pool+n->pos&&p<pool+n->pos+old)return false;
        if(old&&p>=pool+n->pos+old)p-=old;
    }
    release(n);file_revision[i]++;
    if(length){n->pos=state.used;n->len=length;memmove(pool+state.used,p,length);state.used+=length;pool[state.used++]=0;}
    n->modified=get_date(prefs.timezone);fs_change();return true;
}
bool fs_trash(int id){
    Node *n=node(id);if(!n||id<FS_FIRST||fs_child(FS_TRASH,id))return false;
    n->origin=n->parent;n->parent=FS_TRASH;fs_change();return true;
}
bool fs_remove(int id){
    Node *n=node(id);if(!n||id<FS_FIRST||!fs_child(FS_TRASH,id))return false;
    for(int i=FS_FIRST;i<FS_MAX;i++){Node *child=node(i);if(child&&child->parent==id&&!fs_remove(i))return false;}
    release(n);memset(n,0,sizeof *n);file_revision[id]++;fs_change();return true;
}
bool fs_restore(int id){
    Node *n=node(id);if(!n||id<FS_FIRST||n->parent!=FS_TRASH)return false;
    int parent=folder(n->origin)&&!fs_child(FS_TRASH,n->origin)?n->origin:FS_ROOT;
    char name[FS_NAME];
    if(!fs_spare_name(parent,n->name,name))return false;
    COPY(n->name,name);
    return fs_move(id,parent);
}
int fs_event(int y,int m,int d){
    for(int i=0;i<MAX_EVENTS;i++){
        if(agenda_match(state.reminders+i,prefs.event_rule[i],y,m,d))return i;
    }
    return -1;
}
int fs_write_event(int id,int y,int m,int d,const char *s){
    if(y<1900||y>2199||m<1||m>12||d<1||d>month_days(y,m)||
       !s||strlen(s)>=sizeof state.reminders[0].text)return -1;
    if(id==-1&&*s)for(int i=0;i<MAX_EVENTS;i++)if(!state.reminders[i].text[0]){id=i;break;}
    if(id<0||id>=MAX_EVENTS)return -1;
    Reminder *r=&state.reminders[id];
    if(r->text[0]&&(r->year!=y||r->month!=m||r->day!=d))return -1;
    if(!*s||!*r->text)prefs.event_rule[id]=0;
    *r=(Reminder){0};
    if(*s){r->year=y;r->month=m;r->day=d;COPY(r->text,s);}
    fs_change();return id;
}
void size_str(char *s,int cap,u32 n){
    if(n<1024)fmt(s,cap,"%u B",n);
    else{
        u32 unit=n<1048576?1024:1048576;
        u32 tenths=((u64)n*10+unit/2)/unit;
        fmt(s,cap,"%u,%u %s",tenths/10,tenths%10,unit==1024?"KiB":"MiB");
    }
}
static bool terminated(const char *s,int n){for(int i=0;i<n;i++)if(!s[i])return true;return false;}
static bool tree_connected(const State *tree,int id){
    for(int n=0;n<FS_MAX;n++){
        if(!id)return true;
        if(id>=FS_MAX||tree->nodes[id].type!=NODE_FOLDER)return false;
        id=tree->nodes[id].parent;
    }
    return false;
}
bool fs_image_valid(Drive *d,const State *tree,const u8 *data,bool portable){
    const Preferences *p=&tree->settings;
    if(ipv4_validate(&p->ethernet)||!store_validate(d,tree,portable)||tree->used>FS_CAP||
       !terminated(p->name,sizeof p->name)||p->wall>4||p->accent>5||p->icon_style>3||
       p->glass>2||p->auto_lock>4||p->master_gain>101||p->speed<4||p->speed>24||
       p->light<20||p->light>100||p->timezone< -720||p->timezone>840)return false;
    u32 prefix;
    if(!appdata_image_valid(tree,data,&prefix))return false;
    u32 total=prefix;
    for(int i=0;i<FS_MAX;i++){
        const Node *n=tree->nodes+i;
        if(i<FS_FIRST&&(n->type!=(i<6?NODE_FOLDER:NODE_WALL)||n->parent!=(i<6?0:FS_PICTURES)))return false;
        if(!n->type)continue;
        if(n->type>=NODE_COUNT||!terminated(n->name,FS_NAME)||!valid_name(n->name)||
           !tree_connected(tree,n->parent)||(i>=FS_FIRST&&n->type==NODE_WALL))return false;
        if(n->len&&!tree->objects[i].area.chunks){
            if(i<FS_FIRST||n->type==NODE_FOLDER||n->pos<prefix||n->pos>=tree->used||
               n->len>=tree->used-n->pos||data[n->pos+n->len])return false;
            for(int j=FS_FIRST;j<i;j++){
                const Node *f=tree->nodes+j;
                if(f->type&&f->len&&!tree->objects[j].area.chunks&&
                   n->pos<=f->pos+f->len&&f->pos<=n->pos+n->len)return false;
            }
            total+=n->len+1;
        }
    }
    for(int j=0;j<MAX_EVENTS;j++){
        const Reminder *r=tree->reminders+j;
        if(!terminated(r->text,sizeof r->text))return false;
        if(*r->text&&(r->year<1900||r->year>2199||!r->month||r->month>12||
            !r->day||r->day>month_days(r->year,r->month)))return false;
    }
    for(int j=0;j<MAX_BOOKMARKS;j++)if(!terminated(tree->bookmarks[j],sizeof tree->bookmarks[j]))return false;
    return total==tree->used;
}
