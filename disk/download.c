/* Network data enters this layer only after the user has confirmed the
 * destination. An interrupted file leaves no name in the mounted tree.
 * Its unused records can be allocated again without a metadata update. */
#include "download.h"
#include "store.h"
#include "exchange.h"
#include "avi.h"
#include "wave.h"

typedef struct {
    StoreTxn writer;
    u8 block[FS_CHUNK];
    char name[FS_NAME];
    int type;
    u32 profile,received,filled;
} Download;
static Download *job;

bool download_active(void){return job!=NULL;}
void download_cancel(void){
    if(!job)return;
    logf_("Pusula: transfer cancelled received=%u\n",job->received);
    store_cancel(&job->writer);
    secure_erase(job,sizeof *job);
    page_release(job);job=NULL;
}
static bool destination_ready(void){
    return job&&volume&&volume==job->writer.owner&&active_profile==job->profile&&
        !fs_locked&&!fs_failed&&!job->writer.failed;
}
const char *download_begin(const char *name,u32 length){
    if(job||transfer_busy())return "Önce açık dosya aktarımını bitir.";
    if(!volume||fs_failed||fs_locked||!fs_store_capacity())return "Büyük dosyalar için kurulu ve yazılabilir bir profil gerekli.";
    if(!valid_name(name))return "Dosya adı geçersiz.";
    if(length<FS_CHUNK||length>FS_FILE_LIMIT)return "Bu boyutta dosya kaydedilemiyor.";
    int i=FS_FIRST;
    while(i<FS_MAX&&node(i))i++;
    if(i==FS_MAX)return "Profilde yeni bir dosya için yer yok.";
    Download *d=page_acquire(sizeof *d);
    if(!d)return "İndirme için yeterli bellek yok.";
    memset(d,0,sizeof *d);
    if(!store_begin(&d->writer,length,true)){
        page_release(d);
        return "Diskte yeterli alan yok. Ayarlar → Depolama → Alanı yönet bölümünü kontrol et.";
    }
    COPY(d->name,name);
    d->type=exchange_kind(name);
    if(d->type!=NODE_AUDIO&&d->type!=NODE_VIDEO)d->type=NODE_BINARY;
    d->profile=active_profile;job=d;
    logf_("Pusula: transfer started bytes=%u\n",length);
    return NULL;
}
static bool supply(void *arg,u8 *out,u32 count){
    Download *d=arg;
    if(count!=d->filled)return false;
    if(!d->writer.index){
        if(d->type==NODE_VIDEO&&!avi_header(d->block,count))d->type=NODE_BINARY;
        if(d->type==NODE_AUDIO&&audio_format(d->block,count,d->writer.bytes)<0)d->type=NODE_BINARY;
    }
    memcpy(out,d->block,count);return true;
}
bool download_data(const u8 *src,u32 count){
    if(!src||!destination_ready()||count>job->writer.bytes-job->received){
        download_cancel();return false;
    }
    while(count){
        u32 n=min(FS_CHUNK-job->filled,count);
        memcpy(job->block+job->filled,src,n);
        job->received+=n;job->filled+=n;src+=n;count-=n;
        if(job->filled==FS_CHUNK||job->received==job->writer.bytes){
            if(!store_advance(&job->writer,supply,job)){download_cancel();return false;}
            job->filled=0;
            if(job->writer.index==1)logf_("Pusula: transfer first block verified\n");
        }
    }
    return true;
}
int download_finish(void){
    if(!destination_ready()||job->filled||job->received!=job->writer.bytes){
        download_cancel();return -1;
    }
    Extent e;
    int type=job->type,parent=type==NODE_AUDIO?FS_MUSIC:type==NODE_VIDEO?FS_PICTURES:FS_DOCS;
    char name[FS_NAME];
    /* Resolve conflicts at publication time. Other tabs and editors can
     * create a file with this name while the download is running. */
    if(!fs_spare_name(parent,job->name,name)||!store_finish(&job->writer,&e)){
        download_cancel();return -1;
    }
    int id=fs_create(parent,type,name);
    if(id<0||!fs_adopt(id,job->received,&e)){
        if(id>=0){fs_trash(id);fs_remove(id);}
        download_cancel();return -1;
    }
    secure_erase(job,sizeof *job);page_release(job);job=NULL;
    return id;
}
