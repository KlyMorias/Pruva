/* Portable PVB1 backups. No system disk sectors or login keys travel with
 * the archive. The root, user files (including the Trash), calendar, app
 * records and preferences are authenticated. Each unique extent appears
 * once. Physical extents are reseated on the receiving machine.
 *
 * Import is read-only through BK_READY. An approved second pass checks
 * every record again and creates fresh extents in unallocated space. No
 * new tree becomes visible until one normal FS generation is published. */
#include "backup.h"
#include "backup_private.h"
#include "appdata_private.h"
#include "store.h"
#include "input.h"

typedef struct {
    char magic[8];
    u32 rounds,root_size,blocks,index;
    u8 salt[16],archive[16],reserved[12];
    u8 nonce[12],tag[16];
} Prefix;
_Static_assert(sizeof(Prefix)==96,"PVB1 envelope");
enum { BODY=FS_CHUNK-sizeof(Prefix), HEADER_BYTES=128+ROOT_N*512 };
typedef struct { Prefix header; u8 body[BODY]; } Segment;
_Static_assert(sizeof(Segment)==FS_CHUNK,"fat cluster alignment");
typedef struct {
    u32 used,encrypted;
    Date created;
    u8 reserved[96];
    u8 image[];
} Summary;
_Static_assert(sizeof(Summary)==128,"PVB1 manifest");
typedef struct {
    Drive *owner;
    u64 generation;
    Fat fat;
    FatItem input;
    FatStream source;
    VaultKey key;
    Segment block;
    u8 spill[FS_CHUNK];
    u8 archive[16];
    u32 blocks,index,headers,offset,consumed;
    int object;
    Extent staged[FS_MAX];
    StoreTxn writer;
    br_sha256_context sha;
    Summary *summary;
    u32 allocation;
    bool owns_share;
} Context;

BackupInfo backup;
static Context *job;
static const char bad[]="Yedek eksik, hasarlı veya bu sürümle uyumsuz.";
static const char space[]="Bitişik boş alan yetersiz veya hedef disk yazılamıyor.";
static const char changed[]="Kaynak değişti veya disk bağlantısı kesildi.";
static const char memory[]="Yeterli bellek yok. Açık belgeleri kapatıp yeniden dene.";
static const char random_error[]="Güvenli rastgele sayı kaynağı gerekli.";
static const char io_error[]="Yedek dosyası okunamadı. Aygıtın bağlı olduğundan emin ol.";

static State *tree(void){return (State*)job->summary->image;}
static u8 *contents(void){return job->summary->image+ROOT_N*512;}
static u32 block_count(u32 len){return (len+BODY-1)/BODY;}
static void release(void){
    if(!job)return;
    if(job->owns_share)exchange_cancel();
    store_protect(NULL);
    store_cancel(&job->writer);
    derive_cancel();
    if(job->summary){
        secure_erase(job->summary,job->allocation);
        page_release(job->summary);
    }
    secure_erase(job,sizeof *job);page_release(job);job=NULL;
}
void backup_cancel(void){
    release();backup=(BackupInfo){0};
}
static bool fail(const char *msg){
    release();backup.error=msg;backup.phase=BK_ERROR;
    logf_("Backup: stopped (%s)\n",msg);
    return false;
}
static bool init(bool writing,const char *pass){
    if(job||backup.phase==BK_RESTORED)return false;
    backup=(BackupInfo){.exporting=writing};
    if(!volume||fs_failed||fs_dirty||fs_locked||!disk_existing(volume,payload->uuid))
        return fail("Yedekler için kayıtları tamamlanmış bir Pruva diski gerekli.");
    if(transfer_busy())return fail("Önce açık aktarımın bitmesini bekle.");
    if(!pass||strlen(pass)>=PASS_CAP)return fail("Parola çok uzun.");
    int chars=0;
    for(const char *s=pass;*s;chars++)if(utf8_next(&s)<32)return fail("Parola geçersiz.");
    if(chars<PASS_MIN)return fail("En az 12 karakterlik ayrı bir parola belirle.");
    job=page_acquire(sizeof *job);
    if(!job)return fail(memory);
    memset(job,0,sizeof *job);
    job->owner=volume;job->generation=fs_generation;
    return true;
}
static bool allocate_summary(u32 used){
    if(used>FS_CAP)return fail(bad);
    job->allocation=HEADER_BYTES+(u32)align_up(used,512);
    job->summary=page_acquire(job->allocation);
    if(!job->summary)return fail(memory);
    memset(job->summary,0,job->allocation);
    job->headers=block_count(HEADER_BYTES+used);
    return true;
}
static u64 measure(void){
    const State *root=tree();
    u64 total=job->headers;
    backup.contents=root->used;
    backup.events=backup.files=backup.folders=0;
    backup.encrypted=job->summary->encrypted;
    backup.created=job->summary->created;
    for(int i=0;i<MAX_EVENTS;i++)if(root->reminders[i].text[0])backup.events++;
    for(int i=FS_FIRST;i<FS_MAX;i++){
        const Node *n=root->nodes+i;
        if(!n->type)continue;
        if(n->type==NODE_FOLDER)backup.folders++;else backup.files++;
        if(root->objects[i].area.lba==(u64)i){
            total+=block_count(n->len);backup.contents+=n->len;
        }
    }
    return total;
}
bool backup_export(const char *pass){
    if(!init(true,pass)||!allocate_summary(state.used))return false;
    Date d=get_date(prefs.timezone);
    job->summary->used=state.used;job->summary->encrypted=fs_encrypted;
    job->summary->created=d;
    FMT(backup.name,"Pruva %04d-%02d-%02d %02d.%02d.pvb",d.year,d.month,d.day,d.hour,d.minute);
    State *root=tree();
    *root=state;
    memset(root->previous,0,sizeof root->previous);
    memcpy(contents(),fs_record_pool(),state.used);
    for(int i=FS_FIRST;i<FS_MAX;i++)if(fs_chunked(i)){
        int first=FS_FIRST;
        while(first<i&&state.objects[first].area.lba!=state.objects[i].area.lba)first++;
        root->objects[i].area.lba=first;
        memset(root->objects[i].identity,0,16);
    }
    if(!fs_image_valid(volume,root,contents(),true))return fail(bad);
    u64 count=measure();
    if(count>PVB_LIMIT/FS_CHUNK)return fail("Tek bir yedek en çok 896 MiB olabilir.");
    job->blocks=count;backup.bytes=count*FS_CHUNK;
    if(!hardware_entropy(job->archive,16)||!derive_begin(pass,NULL))return fail(random_error);
    const char *error=share_backup_start(backup.name,backup.bytes);
    if(error)return fail(error);
    job->owns_share=true;
    backup.phase=BK_DERIVE;
    logf_("Backup: export files=%u bytes=%u\n",backup.files,backup.bytes);
    return true;
}
static bool rewind_source(void){
    return fat_backup_begin(&job->source,&job->fat,&job->input);
}
static bool next_segment(void){
    return fat_stream_read(&job->source,(u8*)&job->block,FS_CHUNK);
}
static bool matches(const Prefix *p){
    return !memcmp(p->magic,"PRUVAPB1",8)&&p->rounds==VAULT_ROUNDS&&p->root_size==sizeof(State)&&
        p->blocks==job->blocks&&p->index==job->index;
}
bool backup_open(Fat *disk,const FatItem *file,const char *pass){
    if(!init(false,pass))return false;
    if(!disk||!file||!disk->disk||file->directory||!file->bytes||file->bytes>PVB_LIMIT||
       file->bytes%FS_CHUNK||file->name[FS_NAME-1]||!name_suffix(file->name,".pvb"))return fail(bad);
    job->fat=*disk;job->input=*file;
    backup.bytes=file->bytes;COPY(backup.name,file->name);
    job->blocks=file->bytes/FS_CHUNK;
    if(!rewind_source()||!next_segment())return fail(io_error);
    const Prefix *p=&job->block.header;
    if(!matches(p)||job->blocks<block_count(HEADER_BYTES))return fail(bad);
    memcpy(job->archive,p->archive,16);
    if(!derive_begin(pass,p->salt))return fail("Parola işlenemedi.");
    backup.phase=BK_DERIVE;
    logf_("Backup: verifying bytes=%u\n",backup.bytes);
    return true;
}
static bool check_block(void){
    Prefix *p=&job->block.header;
    if(!matches(p)||memcmp(p->archive,job->archive,16)||memcmp(p->salt,job->key.salt,16)||
       !vault_open(&job->key,p->nonce,p->tag,job->block.body,BODY,p,offsetof(Prefix,nonce)))
        return fail(!job->index?"Parola yanlış veya yedek hasarlı.":bad);
    return true;
}
static bool save_block(void){
    Prefix *p=&job->block.header;
    *p=(Prefix){.magic="PRUVAPB1",.rounds=VAULT_ROUNDS,.root_size=sizeof(State),
                .blocks=job->blocks,.index=job->index};
    memcpy(p->salt,job->key.salt,16);memcpy(p->archive,job->archive,16);
    if(!vault_seal(&job->key,p->nonce,p->tag,job->block.body,BODY,p,offsetof(Prefix,nonce)))return fail(random_error);
    const char *err=share_backup_append((const u8*)&job->block);
    return !err||fail(err);
}
static bool manifest(void){
    if(!job->index&&backup.phase==BK_VERIFY){
        u32 used;
        memcpy(&used,job->block.body,4);
        if(!allocate_summary(used))return false;
        if(job->headers>job->blocks)return fail(bad);
    }
    u32 pos=job->index*BODY,n=min(BODY,HEADER_BYTES+job->summary->used-pos);
    u8 *p=(u8*)job->summary+pos;
    if(backup.phase==BK_EXPORT)memcpy(job->block.body,p,n);
    else if(backup.phase==BK_VERIFY){
        memcpy(p,job->block.body,n);
        if(job->index+1==job->headers){
            if(job->summary->used!=tree()->used||job->summary->encrypted>1||
               !fs_image_valid(volume,tree(),contents(),true)||measure()!=job->blocks)return fail(bad);
        }
    }else if(memcmp(p,job->block.body,n))return fail(changed);
    return true;
}
static bool deliver(void *context,u8 *data,u32 bytes){
    memcpy(data,context,bytes);return true;
}
static bool write_object(const u8 *p,u32 n,bool last){
    while(n){
        u32 copy=min(n,FS_CHUNK-job->consumed);
        memcpy(job->spill+job->consumed,p,copy);job->consumed+=copy;p+=copy;n-=copy;
        if(job->consumed==FS_CHUNK||(!n&&last)){
            if(!store_advance(&job->writer,deliver,job->spill))return fail(space);
            job->consumed=0;
        }
    }
    return true;
}
static bool object_data(void){
    const State *root=tree();
    if(!job->offset){
        do{job->object++;}while(job->object<FS_MAX&&root->objects[job->object].area.lba!=(u64)job->object);
        if(job->object>=FS_MAX)return fail(bad);
        br_sha256_init(&job->sha);
        if(backup.phase==BK_IMPORT&&!store_begin(&job->writer,root->nodes[job->object].len,false))
            return fail(space);
    }
    int i=job->object;
    u32 n=min(BODY,root->nodes[i].len-job->offset);
    bool last=job->offset+n==root->nodes[i].len;
    u8 *bytes=job->block.body;
    if(backup.phase==BK_EXPORT&&!fs_read_at(i,job->offset,bytes,n))return fail("Kaynak dosya okunamadı.");
    if(backup.phase==BK_IMPORT){
        if(!write_object(bytes,n,last))return false;
    }else br_sha256_update(&job->sha,bytes,n);
    job->offset+=n;
    if(last){
        u8 hash[32];
        if(backup.phase==BK_IMPORT){
            if(!store_finish(&job->writer,job->staged+i))return fail(space);
            memcpy(hash,job->staged[i].digest,32);
        }else br_sha256_out(&job->sha,hash);
        if(!secure_equal(hash,root->objects[i].digest,32))return fail("Dosyanın bütünlüğü doğrulanamadı.");
        job->offset=0;
    }
    return true;
}
static bool publish(void){
    State *root=tree();
    for(int i=FS_FIRST;i<FS_MAX;i++)if(root->objects[i].area.chunks){
        u64 source=root->objects[i].area.lba;
        if(source>=FS_MAX||!job->staged[source].area.chunks)return fail(bad);
        root->objects[i]=job->staged[source];
    }
    /* Retain device-local and sign-in choices. A backup cannot quietly
     * enable Ethernet, replace the DNS resolver or change keyboard login. */
    root->settings.ethernet=prefs.ethernet;
    root->settings.us=prefs.us;
    root->settings.auto_lock=prefs.auto_lock;
    root->settings.screen_scale=prefs.screen_scale;
    if(!fs_restore_image(job->summary->image))
        return fail("Profilin diske yazıldığı doğrulanamadı. Yeniden başlatıp diski kontrol et.");
    return true;
}
bool backup_restore(bool confirmed){
    if(!job||backup.phase!=BK_READY||!confirmed)return false;
    if(job->summary->encrypted&&!fs_encrypted)return fail("Bu yedek yalnızca şifreli bir Pruva kurulumuna geri yüklenebilir.");
    if(backup.contents-tree()->used>fs_store_capacity())return fail(space);
    if(!rewind_source())return fail(io_error);
    job->index=job->offset=job->consumed=0;job->object=FS_FIRST-1;
    backup.phase=BK_IMPORT;backup.percent=0;
    store_protect(job->staged);
    logf_("Backup: restoring verified data\n");
    return true;
}
static bool advance(void){
    if(!job||volume!=job->owner||fs_locked||fs_dirty||fs_failed||fs_generation!=job->generation)return fail(changed);
    if(backup.phase==BK_EXPORT)memset(job->block.body,0,BODY);
    else{
        if((job->index||backup.phase==BK_IMPORT)&&!next_segment())return fail(io_error);
        if(!check_block())return false;
    }
    if(!job->index||job->index<job->headers){
        if(!manifest())return false;
    }else if(!object_data())return false;
    if(backup.phase==BK_EXPORT&&!save_block())return false;
    job->index++;
    backup.percent=job->index*100/job->blocks;
    if(job->index<job->blocks)return true;
    if(job->offset||job->consumed||job->source.left)return fail(bad);
    if(backup.phase==BK_VERIFY){
        backup.phase=BK_READY;
        logf_("Backup: verified files=%u events=%u\n",backup.files,backup.events);
        return false;
    }
    if(backup.phase==BK_EXPORT){
        COPY(backup.name,exchange_last_name());backup.phase=BK_SAVED;
        logf_("Backup: exported bytes=%u\n",backup.bytes);
    }else{
        if(!publish())return false;
        backup.phase=BK_RESTORED;
        logf_("Backup: restored files=%u events=%u\n",backup.files,backup.events);
    }
    release();return false;
}
void backup_step(void){
    if(!job)return;
    if(backup.phase==BK_DERIVE){
        if(!derive_step()){backup.percent=derive_progress();return;}
        if(!derive_finish(&job->key)){fail("Parola işlenemedi.");return;}
        job->object=FS_FIRST-1;
        backup.phase=backup.exporting?BK_EXPORT:BK_VERIFY;backup.percent=0;
        return;
    }
    if(backup.phase!=BK_IMPORT&&backup.phase!=BK_EXPORT&&backup.phase!=BK_VERIFY)return;
    u64 start=millis();
    for(int i=0;i<8;i++)if(!advance()||millis()-start>=8)return;
}
