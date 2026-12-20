/* Filesystem-wide copy/move transactions. A selection can span several
 * folders, for example when the user selects search results. Metadata can
 * be rolled back without copying the pool: copies only append bytes, and
 * moves never rewrite a file's contents. */
#include "fs.h"
#include "input.h"

bool fs_spare_name(int parent,const char *original,char output[FS_NAME]){
    if(!valid_name(original))return false;
    if(fs_find(parent,original)<0){strcopy(output,original,FS_NAME);return true;}
    char stem[FS_NAME],suffix[FS_NAME];COPY(stem,original);
    int n=strlen(stem),dot=n;
    for(int i=n-1;i>0&&n-i<=12;i--)if(stem[i]=='.'){dot=i;break;}
    COPY(suffix,stem+dot);stem[dot]=0;
    while(dot>FS_NAME-10-(int)strlen(suffix)){dot=prev_char(stem,dot);stem[dot]=0;}
    for(int k=2;k<=FS_MAX+1;k++){
        fmt(output,FS_NAME,"%s (%d)%s",stem,k,suffix);
        if(fs_find(parent,output)<0)return true;
    }
    return false;
}
static int clone_node(int from,int parent,const char *name){
    Node *n=node(from);
    int to=fs_create(parent,n->type,name);
    if(to<0)return -1;
    Node *m=node(to);
    m->tag=n->tag;
    if(fs_chunked(from)){
        state.objects[to]=state.objects[from];m->len=n->len;
    }else if(n->len&&!fs_write(to,fs_data(from),n->len))return -1;
    if(folder(from)){
        for(int i=FS_FIRST;i<FS_MAX;i++){
            Node *child=node(i);
            if(child&&child->parent==from&&clone_node(i,to,child->name)<0)return -1;
        }
    }
    return to;
}
const char *fs_batch(const int *source,int count,int parent,bool move,int *result){
    if(!source||count<1||count>FS_MAX||!folder(parent)||fs_child(FS_TRASH,parent))
        return "Geçerli bir hedef klasör seç.";
    bool picked[FS_MAX]={0};
    for(int i=0;i<count;i++){
        int id=source[i];
        if(id<FS_FIRST||!node(id)||fs_child(FS_TRASH,id)||picked[id])return "Kaynak öğe geçersiz.";
        if(fs_child(id,parent))return "Bir klasörü kendi içine koyamazsın.";
        picked[id]=true;
    }
    int need=0,free_slots=0;
    u64 bytes=0;
    for(int i=FS_FIRST;i<FS_MAX;i++){
        if(!node(i)){free_slots++;continue;}
        int j=i;
        while(j&&!picked[j])j=node(j)->parent;
        if(!j)continue;
        if(i==j)for(int p=node(i)->parent;p;p=node(p)->parent)if(picked[p])
            return "Aynı seçimde bir klasör ve içindeki öğeler bulunuyor.";
        need++;
        if(node(i)->len&&!fs_chunked(i))bytes+=node(i)->len+1;
    }
    if(!move&&need>free_slots)return "Bu kopya dosya sayısı sınırını aşıyor.";
    if(!move&&bytes>FS_CAP-state.used)return "Kopyalama için yeterli alan yok.";
    State before=state;
    bool changed=fs_dirty;
    u32 versions[FS_MAX];memcpy(versions,file_revision,sizeof versions);
    for(int i=0;i<count;i++){
        int id=source[i];char name[FS_NAME];
        int target=-1;
        if(move){
            if(node(id)->parent==parent||fs_move(id,parent))target=id;
        }else if(fs_spare_name(parent,node(id)->name,name)){
            target=clone_node(id,parent,name);
        }
        if(target<0){
            state=before;fs_dirty=changed;memcpy(file_revision,versions,sizeof versions);
            return "Hedefte aynı adlı bir öğe var veya kopya oluşturulamadı.";
        }
        if(result)result[i]=target;
    }
    logf_("Files: %s count=%d target=%d\n",move?"move":"copy",count,parent);
    return NULL;
}
