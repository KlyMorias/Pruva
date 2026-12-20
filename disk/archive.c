#include "archive.h"
#include "exchange.h"
#include "input.h"

typedef struct {
    ZipIndex index;
    int nodes[ZIP_ENTRIES];
} Selection;
static const char out_of_memory[]="Yeterli boş bellek yok.";
static const char source_error[]="Kaynak bulunamadı veya artık kullanılamıyor.";
static const char no_space[]="Yeterli depolama alanı veya dosya yuvası yok.";
static const char full[]="ZIP için en çok 128 öğe, 16 klasör düzeyi ve 8 MiB dosya seç.";
static const u8 *from_file(void *ctx,int i){
    Selection *sel=ctx;
    return fs_data(sel->nodes[i]);
}
static const char *add(Selection *s,int id,int parent,int depth){
    int i=s->index.count;
    if(i==ZIP_ENTRIES||depth>ZIP_DEPTH)return full;
    Node *f=node(id);
    if(!f||id<FS_FIRST||fs_child(FS_TRASH,id))return source_error;
    if(f->len>ZIP_FILE)return full;
    for(int j=0;j<i;j++)if(s->nodes[j]==id)return "Aynı öğeyi iki kez seçemezsin.";
    s->nodes[i]=id;s->index.count++;
    ZipEntry *e=&s->index.entries[i];
    if(parent>=0){
        const char *path=s->index.entries[parent].path;
        if(strlen(path)+1+strlen(f->name)>=ZIP_PATH)return "Klasör yolu ZIP için çok uzun.";
        COPY(e->path,path);CAT(e->path,"/");
    }
    CAT(e->path,f->name);
    Date d=f->modified;
    e->time=(clamp(d.hour,0,23)<<11)|(clamp(d.minute,0,59)<<5)|(clamp(d.second,0,59)/2);
    e->date=((clamp(d.year,1980,2107)-1980)<<9)|(clamp(d.month,1,12)<<5)|clamp(d.day,1,31);
    e->folder=folder(id);e->size=f->len;
    if(e->folder)for(int k=FS_FIRST;k<FS_MAX;k++){
        if(node(k)&&node(k)->parent==id){
            const char *err=add(s,k,i,depth+1);
            if(err)return err;
        }
    }
    return NULL;
}
static void basename_(char *dst,int n,const char *name,bool zip){
    strcopy(dst,name,n);
    int len=strlen(dst);
    if(name_suffix(dst,".zip"))dst[len-=4]=0;
    else if(zip){
        for(int i=len-1;i>0;i--)if(dst[i]=='.'){dst[len=i]=0;break;}
    }
    if(!valid_name(dst)){strcopy(dst,"Arşiv",n);len=strlen(dst);}
    if(zip){
        while(len+4>=n){len=prev_char(dst,len);dst[len]=0;}
        stradd(dst,".zip",n);
    }
}
const char *archive_open(int id,ZipIndex *index){
    Node *n=node(id);
    if(!n||n->type!=NODE_ARCHIVE||fs_child(FS_TRASH,id))return source_error;
    if(n->len>ZIP_LIMIT)return full;
    const u8 *data=fs_data(id);
    return data?zip_index(index,data,n->len):source_error;
}
const char *archive_create(int dest,const int *ids,int count,int *out){
    if(!out||!ids||count<=0||!folder(dest)||fs_child(FS_TRASH,dest))return source_error;
    *out=-1;
    if(count>ZIP_ENTRIES)return full;
    Selection *s=page_acquire(sizeof *s);
    if(!s)return out_of_memory;
    const char *err=NULL;
    for(int i=0;i<count&&!err;i++)err=add(s,ids[i],-1,1);
    u8 *bytes=NULL;
    if(!err){
        u32 capacity=22;
        for(int i=0;i<s->index.count;i++){
            ZipEntry *e=s->index.entries+i;
            capacity+=76+2*(strlen(e->path)+e->folder)+e->size;
        }
        capacity=min(capacity,ZIP_LIMIT);
        bytes=page_acquire(capacity);
        if(!bytes)err=out_of_memory;
        else err=zip_pack(&s->index,from_file,s,bytes,capacity);
    }
    if(!err){
        char name[FS_NAME],unique[FS_NAME];
        basename_(name,sizeof name,count==1?node(ids[0])->name:"Arşiv",true);
        int id=fs_spare_name(dest,name,unique)?fs_create(dest,NODE_ARCHIVE,unique):-1;
        if(id<0)err=no_space;
        else if(!fs_write(id,bytes,s->index.bytes)){
            fs_trash(id);fs_remove(id);err=no_space;
        }else{
            *out=id;
            logf_("ZIP: created id=%d entries=%d raw=%u bytes=%u\n",id,s->index.count,s->index.total,s->index.bytes);
        }
    }
    if(bytes)page_release(bytes);
    page_release(s);return err;
}
typedef struct {
    State state;
    u32 revisions[FS_MAX];
    bool dirty;
} Snapshot;
static bool included(const ZipIndex *archive,int i,int selected){
    if(selected<0||selected==i)return true;
    const ZipEntry *p=archive->entries+selected;
    if(!p->folder)return false;
    const char *name=archive->entries[i].path;
    size_t n=strlen(p->path);
    return !strncmp(name,p->path,n)&&name[n]=='/';
}
static const char *publish(int root,const ZipEntry *e,const u8 *data){
    char path[ZIP_PATH];COPY(path,e->path);
    int dir=root;
    char *part=path;
    while(true){
        char *end=strchr(part,'/');
        if(end)*end=0;
        if(!valid_name(part))return "Dosya adı bu sistemde kullanılamıyor.";
        int id=fs_find(dir,part);
        if(end||e->folder){
            if(id<0)id=fs_create(dir,NODE_FOLDER,part);
            if(id<0||!folder(id))return no_space;
            if(!end)return NULL;
            dir=id;part=end+1;
        }else{
            if(id>=0)return "Aynı adlı iki dosya var.";
            int type=exchange_detect(part,data,e->size);
            id=fs_create(dir,type,part);
            if(id<0||!fs_write(id,data,e->size))return no_space;
            return NULL;
        }
    }
}
const char *archive_extract(int id,u32 revision,int member,bool verify_only,int *out){
    if(out)*out=-1;
    if(!node(id)||file_revision[id]!=revision||(!out&&!verify_only))return source_error;
    ZipIndex *z=page_acquire(sizeof *z);
    if(!z)return out_of_memory;
    u8 *scratch=NULL;
    Snapshot *saved=NULL;
    int root=-1;
    const char *err=archive_open(id,z);
    if(err)goto done;
    if(member< -1||member>=z->count){err=source_error;goto done;}
    if(!z->count&&!verify_only){err="Arşiv boş.";goto done;}
    u32 cap=0;
    for(int i=0;i<z->count;i++)if(included(z,i,member))cap=max(cap,z->entries[i].size);
    scratch=page_acquire(cap+1);
    if(!scratch){err=out_of_memory;goto done;}
    /* All mutations below only append new data. No pre-existing file is
     * replaced. fs_auto runs outside this synchronous operation. Extents
     * have copy-on-write lifetime until a later snapshot is committed. */
    if(!verify_only){
        saved=page_acquire(sizeof *saved);
        if(!saved){err=out_of_memory;goto done;}
        saved->state=state;saved->dirty=fs_dirty;
        memcpy(saved->revisions,file_revision,sizeof file_revision);
        char base[FS_NAME],spare[FS_NAME];
        basename_(base,sizeof base,node(id)->name,false);
        int parent=node(id)->parent;
        root=fs_spare_name(parent,base,spare)?fs_create(parent,NODE_FOLDER,spare):-1;
        if(root<0){err=no_space;goto done;}
    }
    for(int i=0;i<z->count;i++){
        if(!included(z,i,member))continue;
        ZipEntry *e=z->entries+i;
        /* The shared file cache can move between calls to fs_write. */
        const u8 *data=fs_data(id);
        if(!data||!zip_unpack(z,i,data,node(id)->len,scratch,cap)){
            err="ZIP içeriği doğrulanamadı. Kısmi dosya kaydedilmedi.";goto done;
        }
        scratch[e->size]=0;
        if(!verify_only&&(err=publish(root,e,scratch)))goto done;
    }
    if(out)*out=root;
    logf_("ZIP: %s id=%d member=%d target=%d\n",verify_only?"verified":"extracted",id,member,root);
done:
    if(saved){
        if(err){
            state=saved->state;fs_dirty=saved->dirty;
            memcpy(file_revision,saved->revisions,sizeof file_revision);
            logf_("ZIP: extraction rolled back\n");
        }
        page_release(saved);
    }
    if(scratch)page_release(scratch);
    page_release(z);return err;
}
