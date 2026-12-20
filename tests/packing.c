/* Independent bitset oracle for joint snapshot accounting and relocation. */
#include "packing.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

enum { RECORDS=8192, CASES=7000 };
static Plan plan;
static State tree;
static u8 allocated[RECORDS],live[RECORDS],target[RECORDS],after[RECORDS];
static bool moved[FS_MAX];
static u32 seed=17;
static u32 pick(u32 n){
    seed=1664525*seed+1013904223;
    return (seed>>5)%n;
}
static u32 run(const u8 *marked,u32 count,u32 *free){
    u32 gap=0,maxgap=0;
    *free=0;
    for(u32 i=0;i<count;i++){
        if(!marked[i]){gap++;(*free)++;}
        else gap=0;
        if(gap>maxgap)maxgap=gap;
    }
    return maxgap;
}
static u64 tested;
static void exercise(u32 count,u32 step,u64 base){
    memset(&tree,0,sizeof tree);
    memset(live,0,sizeof live);memset(allocated,0,sizeof allocated);
    memset(target,0,sizeof target);memset(moved,0,sizeof moved);
    int id=FS_FIRST;
    u32 filled=0,clones=0;
    for(u32 pos=0;pos<count&&id<FS_MAX;){
        u32 length=min(count-pos,1+pick(30));
        if(pick(5)<3){
            Span a={base+(u64)step*pos,length,0};
            tree.objects[id].area=a;tree.nodes[id++].type=NODE_BINARY;
            filled+=length;
            memset(live+pos,1,length);
            if(pick(4)==1&&id<FS_MAX){
                tree.objects[id].area=a;tree.nodes[id++].type=NODE_BINARY;clones++;
            }
        }
        pos+=length;
    }
    for(int i=FS_FIRST;i<id;i++){
        int j=FS_FIRST+pick(id-FS_FIRST);
        Span t=tree.objects[i].area;
        tree.objects[i].area=tree.objects[j].area;tree.objects[j].area=t;
    }
    memcpy(allocated,live,sizeof live);
    int previous=pick(FS_MAX-FS_FIRST+1);
    for(int i=0;i<previous&&count;i++){
        u32 pos=pick(count),len=min(count-pos,1+pick(13));
        tree.previous[i+FS_FIRST]=(Span){base+(u64)pos*step,len,0};
        memset(allocated+pos,1,len);
    }
    assert(packing_plan(&plan,&tree,base,step,count));
    const StoreSpace *s=&plan.space;
    u32 free,unused;
    assert(s->largest==(u64)run(allocated,count,&free)*FS_CHUNK);
    assert(s->available==(u64)free*FS_CHUNK&&s->shared==clones);
    assert(s->used==(u64)filled*FS_CHUNK&&s->files==(unsigned)id-FS_FIRST);
    assert(s->retained==(u64)(count-free-filled)*FS_CHUNK&&s->capacity==(u64)count*FS_CHUNK);
    memcpy(after,live,sizeof live);
    u64 moved_bytes=0;
    for(unsigned i=0;i<s->moves;i++){
        Move m=plan.move[i];
        assert(m.id>=FS_FIRST&&m.id<id&&!moved[m.id]&&m.lba>=base&&!((m.lba-base)%step));
        moved[m.id]=true;
        Span a=tree.objects[m.id].area;
        u64 from=(a.lba-base)/step,to=(m.lba-base)/step;
        assert(to<count&&a.chunks<=count-to);
        for(u32 k=0;k<a.chunks;k++){
            assert(!live[to+k]&&!target[to+k]&&after[from+k]);
            target[to+k]=after[to+k]=1;
            after[from+k]=0;
        }
        moved_bytes+=(u64)a.chunks*FS_CHUNK;
        tested++;
    }
    assert(moved_bytes==s->relocate);
    assert(s->after==(u64)run(after,count,&unused)*FS_CHUNK&&unused==count-filled);
    assert(s->after>=(u64)run(live,count,&unused)*FS_CHUNK&&s->after>=s->largest);
}
int main(void){
    for(unsigned i=0;i<CASES;i++)
        exercise(i<20?i:pick(RECORDS+1),i&1?129:136,i%3?0x1000000003640ull:0x24100);
    /* Exercise every tree slot plus a very large capacity without a
     * disk-sized allocation. A second snapshot shares every range. */
    memset(&tree,0,sizeof tree);
    u64 base=0x170000000ull,limit=(1ull<<38)+73;
    for(unsigned i=FS_FIRST;i<FS_MAX;i++){
        tree.nodes[i].type=NODE_BINARY;
        tree.previous[i]=tree.objects[i].area=(Span){base+(FS_MAX-i)*136ull*3,1,0};
    }
    assert(packing_plan(&plan,&tree,base,136,limit));
    assert(plan.space.available==(limit-FS_MAX+FS_FIRST)*FS_CHUNK&&!plan.space.retained);
    tree.objects[FS_FIRST].area.lba++;
    assert(!packing_plan(&plan,&tree,base,136,limit));
    assert(!packing_plan(&plan,&tree,base,0,limit));
    assert(!packing_plan(&plan,&tree,base,136,UINT64_MAX));
    printf("PASS %d fragmented banks, %llu non-overlapping copies, exact free space, maximum files, large LBAs\n",
           CASES,(unsigned long long)tested);
}
