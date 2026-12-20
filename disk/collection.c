/* A bounded breadth-first directory import. Other applications can use
 * the filesystem during the copy. Private working memory holds all small
 * data, and the allocator protects unpublished immutable objects. The
 * final mutation is a short, synchronous append or a full rollback. */
#include "collection.h"
#include "store.h"
#include "appdata_private.h"
#include "wave.h"
#include "avi.h"

typedef struct {
    FatItem source;
    u32 local;
    int parent,id,depth,type;
    bool remote;
} Entry;
typedef struct {
    Fat media;
    Drive *owner;
    unsigned profile;
    int next,scan,at;
    Entry item[FS_MAX];
    FatItem children[FAT_LIST_MAX];
    Extent staged[FS_MAX];
    StoreTxn writer;
    FatStream stream;
    u64 total,copied;
    u32 needed,scratch,buffer_at;
    u8 *small;
    bool scanning,from_buffer;
    State before;
    u32 revisions[FS_MAX];
} Collection;
static Collection *plan;
static const char *full="Seçim için yeterli alan veya dosya yuvası yok.";
static const char *unreadable="Dosya okunamadı. Seçimden hiçbir öğe eklenmedi.";

const char *exchange_group_name(void){
    if(!plan)return NULL;
    if(plan->scanning)return "Klasörler taranıyor";
    return plan->at<plan->next?plan->item[plan->at].source.name:"Kaydediliyor";
}
u32 collection_percent(void){
    if(!plan||plan->scanning||!plan->total)return 0;
    return (u32)(plan->copied*100/plan->total);
}
void collection_cancel(void){
    if(!plan)return;
    store_cancel(&plan->writer);
    store_protect(NULL);
    if(plan->small)page_release(plan->small);
    page_release(plan);plan=NULL;
}
static const char *stop(const char *message){
    collection_cancel();return message;
}
static const char *append(Collection *p,const FatItem *src,int parent){
    if(p->next>=FS_MAX)return full;
    if(!valid_name(src->name))return unreadable;
    if(src->directory){
        for(int i=FS_FIRST;i<p->next;i++){
            const FatItem *e=&p->item[i].source;
            if(e->directory&&e->first&&e->first==src->first)return "Klasör döngüsü saptandı.";
        }
    }
    Entry *item=p->item+p->next++;
    item->source=*src;item->parent=parent;
    item->depth=parent<FS_FIRST?0:p->item[parent].depth+1;
    if(item->depth>16)return "Seçimde 16 düzeyden daha derin bir alt klasör var.";
    if(src->directory){item->type=NODE_FOLDER;return NULL;}
    if(src->bytes>FS_FILE_LIMIT)return "Seçimde 512 MiB sınırından büyük bir dosya var.";
    item->type=exchange_kind(src->name);
    if(src->bytes>FS_WHOLE&&!stream_file(item->type))item->type=NODE_BINARY;
    if(item->type==NODE_NOTE&&src->bytes>=32768)item->type=NODE_BINARY;
    p->total+=src->bytes;
    item->remote=fs_store_capacity()&&src->bytes>=FS_CHUNK;
    if(item->remote){
        if(!stream_file(item->type))p->scratch=max(p->scratch,src->bytes+1);
    }else{
        if(src->bytes>FS_WHOLE||src->bytes+1>FS_CAP-p->needed)return full;
        item->local=p->needed;p->needed+=src->bytes+1;
    }
    return NULL;
}
const char *exchange_group(Fat *v,const FatItem *items,const bool *selection,int count){
    if(transfer_busy()||!v||!v->disk||!items||!selection||count<1||count>FAT_LIST_MAX)
        return "Bir klasör ya da dosya seç.";
    int picked=0,first=-1;
    for(int i=0;i<count;i++)if(selection[i]){first=i;picked++;}
    if(!picked)return "Önce aktarılacak öğeleri seç.";
    Collection *p=page_acquire(sizeof *p);
    if(!p)return "Aktarım için bellek yetersiz.";
    plan=p;
    p->owner=volume;p->profile=active_profile;p->media=*v;
    p->scan=p->at=p->next=FS_FIRST;p->scanning=true;
    store_protect(p->staged);
    int parent=FS_DOCS;
    if(picked>1||!items[first].directory){
        FatItem folder={.directory=true};
        COPY(folder.name,valid_name(v->label)?v->label:"Aktarım");
        const char *error=append(p,&folder,parent);
        if(error)return stop(error);
        parent=FS_FIRST;
    }
    for(int i=0;i<count;i++)if(selection[i]){
        const char *error=append(p,&items[i],parent);
        if(error)return stop(error);
    }
    logf_("Exchange: group started roots=%d\n",picked);
    return NULL;
}
static bool room(Collection *p){
    int slots=0;
    for(int i=FS_FIRST;i<FS_MAX;i++)if(!node(i))slots++;
    return slots>=p->next-FS_FIRST&&p->needed<=FS_CAP-state.used;
}
static const char *scan(Collection *p){
    while(p->scan<p->next){
        int index=p->scan++;
        FatItem *folder=&p->item[index].source;
        if(!folder->directory||!folder->first)continue;
        bool truncated;
        int count=fat_list(&p->media,folder,p->children,FAT_LIST_MAX,&truncated);
        if(count<0)return stop(unreadable);
        if(truncated)return stop("Klasör okuma sınırı aşıldı. Daha az öğe seç.");
        for(int i=0;i<count;i++){
            const char *reason=append(p,p->children+i,index);
            if(reason)return stop(reason);
        }
        return NULL;
    }
    if(!room(p))return stop(full);
    if(p->needed||p->scratch){
        p->small=page_acquire(p->needed+p->scratch);
        if(!p->small)return stop("Aktarım için bellek yetersiz.");
    }
    p->scanning=false;
    logf_("Exchange: group scanned items=%d bytes=%lu\n",p->next-FS_FIRST,p->total);
    return NULL;
}
static bool source_chunk(void *ctx,u8 *out,u32 bytes){
    Collection *p=ctx;
    Entry *e=p->item+p->at;
    if(p->from_buffer){
        if(p->buffer_at>e->source.bytes||bytes>e->source.bytes-p->buffer_at)return false;
        memcpy(out,p->small+p->needed+p->buffer_at,bytes);p->buffer_at+=bytes;
    }else{
        if(!fat_stream_read(&p->stream,out,bytes))return false;
        /* Unknown or malformed media stays available as opaque data. */
        if(!p->writer.index&&((e->type==NODE_VIDEO&&!avi_header(out,bytes))||
           (e->type==NODE_AUDIO&&audio_format(out,bytes,e->source.bytes)<0)))e->type=NODE_BINARY;
    }
    p->copied+=bytes;
    return true;
}
static const char *next_file(Collection *p,Entry *e){
    if(e->source.directory){p->at++;return NULL;}
    u32 bytes=e->source.bytes;
    if(!p->writer.owner){
        p->from_buffer=!e->remote||!stream_file(e->type);
        if(p->from_buffer){
            u8 *buf=p->small+(e->remote?p->needed:e->local);
            if(!fat_read(&p->media,&e->source,buf,FS_WHOLE))return stop(unreadable);
            buf[bytes]=0;
            e->type=exchange_detect(e->source.name,buf,bytes);
            if(!e->remote){p->copied+=bytes;p->at++;return NULL;}
            p->buffer_at=0;
        }else if(!fat_stream_begin(&p->stream,&p->media,&e->source))return stop(unreadable);
        if(!store_begin(&p->writer,bytes,true))return stop(full);
    }
    if(!store_advance(&p->writer,source_chunk,p))return stop(unreadable);
    if(p->writer.index==p->writer.file.area.chunks){
        if(!store_finish(&p->writer,p->staged+p->at))return stop("Diskteki kopya doğrulanamadı.");
        p->at++;
    }
    return NULL;
}
static const char *publish(Collection *p,int *saved){
    if(!room(p))return stop(full);
    bool was_dirty=fs_dirty;
    p->before=state;
    memcpy(p->revisions,file_revision,sizeof p->revisions);
    for(int i=FS_FIRST;i<p->next;i++){
        Entry *e=p->item+i;
        int parent=e->parent<FS_FIRST?e->parent:p->item[e->parent].id;
        char name[FS_NAME];
        if(!fs_spare_name(parent,e->source.name,name))goto rollback;
        e->id=fs_create(parent,e->type,name);
        if(e->id<0)goto rollback;
        if(!e->source.directory&&e->source.bytes){
            if(e->remote){
                if(!fs_adopt(e->id,e->source.bytes,p->staged+i))goto rollback;
            }else if(!fs_write(e->id,p->small+e->local,e->source.bytes))goto rollback;
        }
    }
    *saved=p->item[FS_FIRST].id;
    logf_("Exchange: group published items=%d root=%d bytes=%lu\n",p->next-FS_FIRST,*saved,p->copied);
    return stop(NULL);
rollback:
    if(state.used>p->before.used)secure_erase(fs_record_pool()+p->before.used,state.used-p->before.used);
    state=p->before;fs_dirty=was_dirty;
    memcpy(file_revision,p->revisions,sizeof p->revisions);
    return stop("Seçim kopyalanamadı. Hiçbir öğe eklenmedi.");
}
const char *collection_step(int *saved){
    Collection *p=plan;
    if(!p)return "Etkin aktarım yok.";
    if(p->owner!=volume||p->profile!=active_profile||fs_failed||fs_locked)
        return stop("Hedef artık kullanılamıyor.");
    if(p->scanning)return scan(p);
    u64 start=millis();
    for(int i=0;i<6;i++){
        if(p->at==p->next)return publish(p,saved);
        const char *error=next_file(p,p->item+p->at);
        if(error)return error;
        if(millis()-start>=8)break;
    }
    return NULL;
}
