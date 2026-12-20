/* Check and reorganize a single profile without changing the disk format.
 * A live object is never moved in place. First verify the committed root
 * and every unique object, then copy into holes, read back, and publish
 * all new descriptors in one normal two-generation PruvaFS transaction. */
#include "care.h"
#include "store.h"
#include "exchange.h"
#include "filehash.h"

typedef struct {u64 lo,hi;} Range; /* half-open, measured in store records */
typedef struct {int id;u64 lba;} Move;
typedef struct {
    Range used[FS_MAX*2],gap[FS_MAX+1],original[FS_MAX+1];
    int id[FS_MAX];
    unsigned n;
    Move move[FS_MAX];
    StoreSpace space;
    u64 base,limit;
    unsigned stride;
} Plan;

typedef struct {
    Plan plan;
    Drive *owner;
    unsigned profile,at;
    u64 generation,checked,total;
    FileHash hash;
    StoreTxn writer;
    Extent staged[FS_MAX];
    u8 copy[FS_CHUNK];
    bool holding;
} Session;

CareStatus care;
static Session *session;
static const char changed[]="Oturum veya disk değişti. İşlem durduruldu.";
static const char damage[]="Dosya okunamadı veya doğrulama değeri eşleşmedi.";
static const char failed[]="Disk kaydı doğrulanamadı. Bağlantıyı kontrol et.";

static u64 width(Range r){return r.hi-r.lo;}
static bool allowed(void){
    return volume&&!fs_locked&&!fs_failed&&!fs_dirty&&!exchange_busy()&&store_idle();
}
static void sort_add(Plan *p,unsigned *count,Span span,int id){
    if(!span.chunks)return;
    u64 lo=(span.lba-p->base)/p->stride;
    unsigned at=(*count)++;
    while(at&&p->used[at-1].lo>lo){
        p->used[at]=p->used[at-1];
        if(id>=0)p->id[at]=p->id[at-1];
        at--;
    }
    p->used[at]=(Range){lo,lo+span.chunks};
    if(id>=0)p->id[at]=id;
}
/* Choose a destination outside the free run being grown. Use the far
 * edge of each hole, so a partial allocation leaves its near edge free. */
static int destination(const Plan *p,unsigned left,unsigned right,unsigned i){
    u64 need=width(p->used[i]),best=UINT64_MAX;
    int selected=-1;
    for(unsigned k=0;k<=p->n;k++){
        if(k>=left&&k<=right)continue;
        u64 room=width(p->gap[k]);
        if(need<=room&&room<best){selected=k;best=room;}
    }
    return selected;
}
static void arrange(Plan *p,unsigned anchor){
    unsigned left=anchor,right=anchor;
    StoreSpace *s=&p->space;
    u64 size=width(p->gap[anchor]);
    while(size){
        int a=-1,b=-1;
        if(left&&p->gap[left].lo==p->original[left].lo)
            a=destination(p,left,right,left-1);
        if(right<p->n&&p->gap[right].hi==p->original[right].hi)
            b=destination(p,left,right,right);
        if(a<0&&b<0)break;
        /* Prefer the move that copies fewer records. */
        bool before=b<0||(a>=0&&width(p->used[left-1])<=width(p->used[right]));
        int target=before?a:b;
        unsigned src=before?left-1:right;
        u64 n=width(p->used[src]),to;
        Range *gap=p->gap+target;
        if((unsigned)target<left){to=gap->lo;gap->lo+=n;}
        else{gap->hi-=n;to=gap->hi;}
        unsigned next=before?--left:++right;
        size+=n+width(p->gap[next]);
        s->relocate+=n*FS_CHUNK;
        p->move[s->moves++]=(Move){p->id[src],p->base+to*p->stride};
    }
    s->after=size*FS_CHUNK;
}
static bool plan_make(Plan *p){
    memset(p,0,sizeof *p);
    if(!allowed()||!store_validate(volume,&state,false))return false;
    StoreSpace *s=&p->space;
    s->capacity=fs_store_capacity();
    s->repair=fs_recovered;
    p->base=plan_store(disk_plan(volume),volume->profiles,active_profile);
    p->limit=s->capacity/FS_CHUNK;p->stride=store_stride(volume);
    for(int i=FS_FIRST;i<FS_MAX;i++){
        if(!node(i))continue;
        s->items++;
        if(folder(i))continue;
        s->files++;
        if(!fs_chunked(i))continue;
        Span span=state.objects[i].area;
        int j=FS_FIRST;
        while(j<i&&state.objects[j].area.lba!=span.lba)j++;
        if(j<i){s->shared++;continue;}
        s->used+=(u64)span.chunks*FS_CHUNK;
        sort_add(p,&p->n,span,i);
    }
    u64 pos=0;
    unsigned anchor=0;
    for(unsigned k=0;k<=p->n;k++){
        u64 end=k==p->n?p->limit:p->used[k].lo;
        if(end<pos||end>p->limit)return false;
        p->gap[k]=p->original[k]=(Range){pos,end};
        if(width(p->gap[k])>=width(p->gap[anchor]))anchor=k;
        if(k<p->n)pos=p->used[k].hi;
    }
    arrange(p,anchor);
    /* The previous tree can have duplicate references or share ranges
     * with the present tree. Take a union, never a sum of both snapshots. */
    unsigned all=p->n;
    for(int i=FS_FIRST;i<FS_MAX;i++)sort_add(p,&all,state.previous[i],-1);
    pos=0;
    for(unsigned k=0;k<=all;k++){
        u64 end=k==all?p->limit:p->used[k].lo;
        if(end>pos){
            u64 n=(end-pos)*FS_CHUNK;
            s->available+=n;
            if(s->largest<n)s->largest=n;
        }
        if(k<all&&pos<p->used[k].hi)pos=p->used[k].hi;
    }
    if(s->used+s->available>s->capacity)return false;
    s->retained=s->capacity-s->used-s->available;
    return s->largest<=s->after&&s->after<=s->capacity-s->used;
}
bool care_space(StoreSpace *out){
    if(!out||session)return false;
    Plan *p=page_acquire(sizeof *p);
    if(!p)return false;
    bool ok=plan_make(p);
    if(ok)*out=p->space;
    page_release(p);return ok;
}
bool care_running(void){return session!=NULL;}
static void close_session(void){
    if(!session)return;
    store_cancel(&session->writer);
    if(session->holding)store_protect(NULL);
    secure_erase(session,sizeof *session);page_release(session);session=NULL;
}
void care_cancel(void){
    if(session)logf_("Care: cancelled phase=%d\n",care.phase);
    close_session();care=(CareStatus){0};
}
static void stop(const char *error){
    close_session();
    care.error=error;
    care.phase=error?CARE_ERROR:CARE_DONE;
    if(!error){care.percent=100;care.current=-1;}
    logf_("Care: %s pack=%d verified=%u moved=%u\n",error?"stopped":"done",care.pack,care.verified,care.moved);
}
bool care_begin(bool pack,bool confirmed){
    if(session||(pack&&!confirmed)||!allowed())return false;
    Session *c=page_acquire(sizeof *c);
    if(!c)return false;
    memset(c,0,sizeof *c);
    StoreSpace *s=&c->plan.space;
    if(!plan_make(&c->plan)||(pack&&!s->moves&&!s->retained&&!s->repair)){
        page_release(c);return false;
    }
    c->profile=active_profile;c->generation=fs_generation;c->owner=volume;
    c->total=s->used+(pack?s->relocate:0);
    session=c;care=(CareStatus){.phase=CARE_ROOT,.pack=pack,.current=-1};
    logf_("Care: started pack=%d objects=%u moves=%u\n",pack,c->plan.n,s->moves);
    return true;
}
static void verify_one(Session *c){
    if(c->at==c->plan.n){
        care.current=-1;
        if(!care.pack){stop(NULL);return;}
        care.phase=CARE_REFRESH;
        return;
    }
    int id=c->plan.id[c->at];
    if(!c->hash.total){
        care.current=id;
        if(!filehash_start(&c->hash,id)){stop(changed);return;}
    }
    filehash_step(&c->hash);
    if(c->hash.error){stop(damage);return;}
    c->checked+=FS_CHUNK;
    if(c->hash.complete){
        c->at++;care.verified++;
        c->hash=(FileHash){0};
    }
}
/* Advance the older bank only after validating the entire active tree.
 * This drops references retained for an earlier save. The two banks
 * still point to complete snapshots of the current content. */
static bool refresh(Session *c){
    fs_change();
    if(!fs_save())return false;
    c->generation=fs_generation;
    return true;
}
static bool supply(void *src,u8 *out,u32 n){
    memcpy(out,src,n);return true;
}
static void move_one(Session *c){
    if(care.moved==c->plan.space.moves){
        care.current=-1;care.phase=CARE_PUBLISH;return;
    }
    Move *m=c->plan.move+care.moved;
    int id=m->id;care.current=id;
    StoreTxn *t=&c->writer;
    if(!t->owner&&!store_relocate(t,node(id)->len,m->lba)){
        stop("Hedef alan artık boş değil veya diske erişilemiyor.");return;
    }
    u32 off=t->index*FS_CHUNK,n=min(FS_CHUNK,t->bytes-off);
    if(!fs_read_at(id,off,c->copy,n)){stop(damage);return;}
    if(!store_advance(t,supply,c->copy)){stop(failed);return;}
    c->checked+=FS_CHUNK;
    if(t->index<t->file.area.chunks)return;
    Extent replacement;
    if(!store_finish(t,&replacement)||
       !secure_equal(replacement.digest,state.objects[id].digest,32)){stop(failed);return;}
    for(int i=FS_FIRST;i<FS_MAX;i++)
        if(state.objects[i].area.lba==state.objects[id].area.lba)c->staged[i]=replacement;
    care.moved++;
}
static void publish(Session *c){
    if(!fs_check_committed()){stop(changed);return;}
    /* Only descriptors change. Preserve dates, revisions, open file
     * positions and all references shared by user-visible copies. */
    for(int i=FS_FIRST;i<FS_MAX;i++)if(c->staged[i].area.chunks){
        Extent old=state.objects[i];
        state.objects[i]=c->staged[i];
        c->staged[i]=old;
    }
    if(!refresh(c)){
        for(int i=FS_FIRST;i<FS_MAX;i++)if(c->staged[i].area.chunks)state.objects[i]=c->staged[i];
        stop(failed);return;
    }
    if(!refresh(c)){stop("Yerleşim kaydedildi. İkinci kopya henüz doğrulanamadı.");return;}
    stop(NULL);
}
void care_step(void){
    Session *c=session;
    if(!c)return;
    if(!volume||volume!=c->owner||fs_locked||fs_dirty||fs_failed||exchange_busy()||
       c->profile!=active_profile||c->generation!=fs_generation){stop(changed);return;}
    u64 start=millis();
    enum CarePhase phase=care.phase;
    for(int i=0;i<8&&session&&care.phase==phase;i++){
        switch(phase){
            case CARE_ROOT:
                if(!fs_check_committed()){stop("Etkin kayıt doğrulanamadı. Disk ve boş belleği kontrol et.");return;}
                care.phase=CARE_VERIFY;
                break;
            case CARE_VERIFY:verify_one(c);break;
            case CARE_REFRESH:
                if(!fs_check_committed()){stop(changed);return;}
                if((c->plan.space.retained||c->plan.space.repair)&&!refresh(c)){stop(failed);return;}
                if(!c->plan.space.moves){stop(NULL);return;}
                store_protect(c->staged);c->holding=true;care.phase=CARE_MOVE;
                break;
            case CARE_MOVE:move_one(c);break;
            case CARE_PUBLISH:publish(c);return;
            default:stop(changed);return;
        }
        if(millis()-start>=8)break;
    }
    if(session)care.percent=c->total?(unsigned)(c->checked*99/c->total):99;
}
