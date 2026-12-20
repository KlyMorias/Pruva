/* Pure, deterministic layout planner. No disk I/O or heap allocation.
 * The caller validates the tree including its duplicate descriptors.
 * Targets only use gaps in the live tree. Reclaiming retained records
 * requires a separate verified bank refresh before the first copy. */
#include "packing.h"

static u64 width(Range r){return r.hi-r.lo;}
static bool inside_partition(const Plan *p,Span a){
    if(!a.chunks)return !a.lba;
    if(a.lba<p->base||(a.lba-p->base)%p->stride)return false;
    u64 index=(a.lba-p->base)/p->stride;
    return index<p->limit&&a.chunks<=p->limit-index;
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
bool packing_plan(Plan *p,const State *tree,u64 base,u32 stride,u64 blocks){
    if(!p||!tree||!stride||!base||blocks>(UINT64_MAX-base)/stride||blocks>UINT64_MAX/FS_CHUNK)
        return false;
    memset(p,0,sizeof *p);
    StoreSpace *s=&p->space;
    p->base=base;p->limit=blocks;p->stride=stride;
    s->capacity=blocks*FS_CHUNK;
    for(int i=FS_FIRST;i<FS_MAX;i++){
        if(!inside_partition(p,tree->objects[i].area)||!inside_partition(p,tree->previous[i]))return false;
        if(!tree->nodes[i].type)continue;
        s->items++;
        if(tree->nodes[i].type==NODE_FOLDER)continue;
        s->files++;
        if(!tree->objects[i].area.chunks)continue;
        Span span=tree->objects[i].area;
        int j=FS_FIRST;
        while(j<i&&tree->objects[j].area.lba!=span.lba)j++;
        if(j<i){
            if(tree->objects[j].area.chunks!=span.chunks)return false;
            s->shared++;continue;
        }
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
    for(int i=FS_FIRST;i<FS_MAX;i++)sort_add(p,&all,tree->previous[i],-1);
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
