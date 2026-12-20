#include "base.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static BootInfo bi;
BootInfo *boot=&bi;
void panic(const char *msg){puts(msg);abort();}
void logf_(const char *s,...){(void)s;}
int main(void){
    u8 *buf=aligned_alloc(65536,129ul<<20);
    assert(buf);
    bi.arena=(u64)(buf+4096);bi.arena_mib=128;arena_init();
    void *permanent=alloc(123,65536);
    assert(!((u64)permanent&65535));
    assert(!page_acquire(0)&&!page_acquire(~0ull)&&!page_release(NULL)&&!page_release(permanent));
    size_t largest=page_largest(),used=heap_used;
    assert(largest==16<<20);
    void *a=page_acquire(31),*b=page_acquire(5612),*c=page_acquire(1);
    assert(b==(u8*)a-8192&&c==(u8*)b-4096);
    assert(!page_release((u8*)b+4096));
    memset(b,55,8192);assert(page_release(b)&&!page_release(b));
    for(int i=0;i<8192;i++)assert(((u8*)b)[i]==0);
    assert(page_acquire(8192)==b);
    assert(page_release(a)&&page_release(c)&&page_release(b));
    assert(page_largest()==largest&&heap_used==used);
    u8 *live[260]={0};size_t length[260]={0};
    for(unsigned int j=0;j<13000;j++){
        int i=rand()%260;
        if(live[i]){
            assert(live[i][0]==(u8)(i+1)&&live[i][length[i]-1]==(u8)(i+1));
            assert(page_release(live[i]));live[i]=NULL;
        }else{
            length[i]=rand()%150000+1;
            live[i]=page_acquire(length[i]);
            if(!live[i])continue;
            assert((u64)live[i]%4096==0);
            assert(!*live[i]&&!live[i][length[i]-1]);
            for(int k=0;k<260;k++)if(k!=i&&live[k])
                assert(live[i]+length[i]<=live[k]||live[k]+length[k]<=live[i]);
            memset(live[i],i+1,length[i]);
        }
    }
    for(int i=0;i<260;i++)if(live[i])assert(page_release(live[i]));
    assert(heap_used==used&&page_largest()==largest);
    void *max=page_acquire(largest);assert(max&&!page_acquire(1)&&page_largest()==0);
    memset(max,51,largest);
    assert(!page_trim(NULL,1)&&!page_trim(max,0)&&!page_trim(max,largest+1));
    assert(page_trim(max,4098)&&page_largest()==largest-8192);
    assert(((u8*)max)[4097]==51&&((u8*)max)[4098]==0&&((u8*)max)[largest-1]==0);
    void *tail=page_acquire(largest-8192);
    assert(tail==(u8*)max+8192&&page_largest()==0);
    assert(page_release(tail)&&page_release(max)&&heap_used==used);free(buf);
    puts("PASS aligned DMA, page reuse, full arena, wipe on release, randomized fragmentation and accounting");
}
