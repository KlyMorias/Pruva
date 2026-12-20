/* A fake block device enforces partition boundaries and refuses writes. */
#include "exchange.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
enum { OFFSET=2048, CAP=131072 };
static u8 *source;
static u64 fault;
static bool transfer(void *unused,u64 lba,u32 n,void *buf,bool write){
    (void)unused;
    assert(!write&&n&&n<=IO_SECTORS);
    assert(lba==0||(lba>=OFFSET&&lba+n<=OFFSET+CAP));
    if(fault&&lba<=fault&&fault<lba+n)return false;
    memcpy(buf,source+lba*512,n*512);
    return true;
}
void logf_(const char *fmt,...){(void)fmt;}
static Drive drive={.sectors=OFFSET+CAP,.transfer=transfer};
static void verify(const char *file){
    FILE *f=fopen(file,"rb");assert(f);
    u8 *b=source+OFFSET*512;
    assert(fread(b,512,CAP,f)==CAP);fclose(f);
    unsigned width=1u<<b[108];
    drive.logical_bytes=width;
    u32 factor=width/512,start=OFFSET/factor,n=CAP/factor;
    memcpy(source+446+8,&start,4);memcpy(source+446+12,&n,4);
    if(factor>1){
        Fat temp;
        b[width-1]^=1;assert(!fat_find(&temp,&drive));b[width-1]^=1;
        b[12*width-1]^=2;assert(!fat_find(&temp,&drive));b[12*width-1]^=2;
    }
    Fat v;FatItem top[3],files[5],test[5];
    bool partial;
    assert(!fat_mount(&v,&drive,OFFSET,CAP-1));
    assert(fat_find(&v,&drive)&&v.bits==EXFAT&&v.start==OFFSET&&!strcmp(v.label,"Kıyı"));
    assert(fat_list(&v,NULL,top,3,&partial)==1&&!partial&&top[0].directory&&top[0].contiguous);
    assert(!strcmp(top[0].name,"Ada Arşivi"));
    assert(fat_list(&v,top,files,5,&partial)==4&&!partial);
    assert(fat_list(&v,top,test,3,&partial)==3&&partial);
    assert(!strcmp(files[0].name,"Yolculuk notları.txt"));
    assert(!strcmp(files[1].name,"Gözlem.bin")&&!files[1].contiguous);
    assert(!strcmp(files[2].name,"Aralık.bin")&&files[2].initialized==73907);
    assert(files[3].bytes==0&&files[3].first==0);
    u8 *out=malloc(files[1].bytes+2);assert(out);
    FatStream s;
    assert(!fat_stream_begin(&s,&v,top));
    assert(fat_read(&v,files+3,out,1));
    for(int j=0;j<3;j++){
        FatItem *p=files+j;
        memset(out,0x7e,p->bytes+2);
        assert(fat_stream_begin(&s,&v,p));
        assert(!fat_stream_read(&s,out,p->bytes+1));
        while(s.left){
            int n=min(s.left,1+rand()%94681);
            assert(fat_stream_read(&s,out+1+p->bytes-s.left,n));
        }
        assert(out[0]==0x7e&&out[p->bytes+1]==0x7e);
        if(j==0){
            const char msg[]="İstanbul Boğazı\nBir çay, iki simit ve köpüklü bir deniz.\n";
            assert(sizeof msg-1==p->bytes&&!memcmp(out+1,msg,p->bytes));
        }
        if(j==2)for(u32 i=0;i<p->bytes;i++)assert(out[i+1]==(i<73907?i%251:0));
        if(j==1){
            u8 *all=malloc(p->bytes);
            assert(all&&fat_stream_begin(&s,&v,p)&&fat_stream_read(&s,all,p->bytes));
            assert(!memcmp(all,out+1,p->bytes));free(all);
        }
    }
    /* An unset allocation bit must stop the transfer before any bytes
     * from the corresponding free cluster reach the destination. */
    u32 first=files[1].first;
    u8 *bit=b+512*(v.data+(v.bitmap-2)*v.per_cluster)+(first-2)/8;
    u8 mask=1u<<((first-2)%8);
    *bit^=mask;out[0]=0x74;
    assert(fat_stream_begin(&s,&v,files+1)&&!fat_stream_read(&s,out,512)&&out[0]==0x74);
    *bit^=mask;
    u32 *next=(u32*)(b+v.fat*512)+first,original=*next;
    u32 wrong[]={0,1,first,0xfffffff7,0xffffffff,v.clusters+2};
    for(int i=0;i<COUNT(wrong);i++){
        *next=wrong[i];
        assert(fat_stream_begin(&s,&v,files+1));
        assert(!fat_stream_read(&s,out,files[1].bytes));
    }
    *next=original;
    fault=OFFSET+v.data+(files[0].first-2)*v.per_cluster;
    assert(!fat_read(&v,files,out,files[0].bytes));fault=0;
    u8 *set=b+512*(v.data+(top[0].first-1)*v.per_cluster)-32;
    set[2]^=1;
    assert(fat_list(&v,top,test,5,&partial)==3);
    set[2]^=1;
    for(int i=0;i<2048;i++){
        size_t pos=rand()%512;u8 old=set[pos];set[pos]=rand();
        int found=fat_list(&v,top,test,5,&partial);
        assert(found>=-1&&found<=5);
        set[pos]=old;
    }
    for(int i=0;i<128;i++){
        if(i==106||i==107||i==112)continue;
        b[i]^=1;assert(!fat_mount(&v,&drive,OFFSET,CAP));b[i]^=1;
    }
    assert(fat_find(&v,&drive));
    free(out);
    printf("PASS %u-byte sectors and %u-byte exFAT clusters, MBR, Unicode, EOF, bounds, allocation and read faults\n",width,v.per_cluster*512);
}
int main(int argc,char **argv){
    assert(argc>=3);
    source=calloc(OFFSET+CAP,512);assert(source);
    source[510]=0x55;source[511]=0xaa;source[446+4]=7;
    for(int i=1;i<argc;i++)verify(argv[i]);
    free(source);
}
