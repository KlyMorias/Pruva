/* Read-only exFAT with 512, 1024, 2048 or 4096-byte sectors. Stream data and bitmap
 * addresses are checked against both the partition and the volume. File
 * lengths are independent of ValidDataLength. Uninitialised space reads
 * as zero, never as bytes left by a previous allocation. */
#include "exfat.h"
#include "input.h"

enum { DIRECTORY_BUDGET=512, MAX_SET=19 };
static u16 get16(const u8 *p){u16 v;memcpy(&v,p,2);return v;}
static u32 get32(const u8 *p){u32 v;memcpy(&v,p,4);return v;}
static u64 get64(const u8 *p){u64 v;memcpy(&v,p,8);return v;}
static bool valid(const Fat *v,u32 cluster){return cluster>=2&&cluster-2<v->clusters;}
static bool read_at(const Fat *v,u64 lba,u32 n,void *to){
    return lba<v->sectors&&n<=v->sectors-lba&&disk_read(v->disk,v->start+lba,n,to);
}
static u64 location(const Fat *v,u32 cluster){
    return v->data+(u64)(cluster-2)*v->per_cluster;
}
/* 0 is the clean end of the FAT chain. An invalid link or I/O failure
 * is represented by UINT32_MAX and cannot be treated as EOF. */
static u32 linked(Fat *v,u32 cluster){
    if(!valid(v,cluster))return ~0u;
    u64 page=v->fat+cluster/128;
    if(v->cache_sector!=page){
        v->cache_sector=UINT64_MAX;
        if(!read_at(v,page,1,v->cache))return ~0u;
        v->cache_sector=page;
    }
    u32 n=get32(v->cache+4*(cluster%128));
    if(n==~0u)return 0;
    return valid(v,n)&&n!=cluster?n:~0u;
}
static bool allocated(Fat *v,u32 cluster){
    if(!valid(v,cluster))return false;
    u32 bit=cluster-2,page=bit/4096;
    if(page!=v->bitmap_page){
        u32 desired=page/v->per_cluster;
        if(desired<v->bitmap_index){
            v->bitmap_index=0;v->bitmap_cluster=v->bitmap;
        }
        /* Avoid enormous seeks along tiny clusters on a corrupt volume. */
        if(desired-v->bitmap_index>4096)return false;
        while(v->bitmap_index<desired){
            u32 next=linked(v,v->bitmap_cluster);
            if(!valid(v,next))return false;
            v->bitmap_cluster=next;v->bitmap_index++;
        }
        v->bitmap_page=~0u;
        if(!read_at(v,location(v,v->bitmap_cluster)+page%v->per_cluster,1,v->bitmap_cache))return false;
        v->bitmap_page=page;
    }
    return !!(v->bitmap_cache[(bit/8)%512]&(1u<<(bit%8)));
}
static bool name(const u16 *input,int count,char *out,int size){
    int n=0;
    for(int i=0;i<count;i++){
        u32 c=input[i];
        if(c>=0xd800&&c<=0xdbff){
            if(++i>=count||input[i]<0xdc00||input[i]>0xdfff)return false;
            c=0x10000+((c-0xd800)<<10)+(input[i]-0xdc00);
        }else if(c>=0xdc00&&c<=0xdfff)return false;
        if(c<32||c==127||c==0xffff||(c>=0x202a&&c<=0x202e)||(c>=0x2066&&c<=0x2069))return false;
        if(c<128&&strchr("\"*/:<>?\\|",c))return false;
        char utf8[4];int bytes=utf8_write(utf8,c);
        if(n+bytes>=size)return false;
        memcpy(out+n,utf8,bytes);n+=bytes;
    }
    out[n]=0;return valid_name(out);
}
static bool metadata(Fat *v,int active){
    u32 cl=v->root_cluster;
    int budget=DIRECTORY_BUDGET;
    bool table=false;
    while(valid(v,cl)&&budget>0){
        for(u32 s=0;s<v->per_cluster&&budget>0;s++,budget--){
            u8 block[512];
            if(!read_at(v,location(v,cl)+s,1,block))return false;
            for(const u8 *entry=block;entry<block+512;entry+=32){
                if(!*entry)goto finish;
                if(*entry==0x81&&entry[1]==active){
                    u32 map=get32(entry+20);
                    if(v->bitmap||!valid(v,map)||map==v->root_cluster||
                       get64(entry+24)!=(v->clusters+7ull)/8)return false;
                    v->bitmap=v->bitmap_cluster=map;
                }else if(*entry==0x82){
                    if(table||!valid(v,get32(entry+20))||!get64(entry+24)||get64(entry+24)>131072)return false;
                    table=true;
                }else if(*entry==0x83&&entry[1]&&entry[1]<=11){
                    u16 units[11];
                    char label[sizeof v->label];
                    memcpy(units,entry+2,entry[1]*2);
                    if(name(units,entry[1],label,sizeof label))COPY(v->label,label);
                }
                if(table&&v->bitmap&&strcmp(v->label,"USB"))goto finish;
            }
        }
        cl=linked(v,cl);
    }
finish:
    return table&&v->bitmap&&allocated(v,v->bitmap)&&allocated(v,v->root_cluster);
}
static bool boot_record(Fat *v,Drive *d,u64 start,u64 count){
    /* The checksum covers all eleven full logical sectors, including
     * bytes beyond the first 512. Check incrementally to bound the stack. */
    u8 header[512],sector[4096];
    if(count<24||!disk_read(d,start,1,header))return false;
    if(memcmp(header+3,"EXFAT   ",8)||get16(header+510)!=0xaa55||get16(header+104)!=0x100||
       header[108]<9||header[108]>12||header[109]>25-header[108]||
       (header[110]!=1&&header[110]!=2))return false;
    for(int i=11;i<64;i++)if(header[i])return false;
    u32 sum=0,bytes=1u<<header[108],factor=bytes/512;
    if(count<24*factor)return false;
    for(int part=0;part<12;part++){
        if(!disk_read(d,start+part*factor,factor,sector))return false;
        if(!part&&memcmp(header,sector,512))return false;
        if(part<11){
            for(u32 i=0;i<bytes;i++)if(part||(i!=106&&i!=107&&i!=112))
                sum=((sum<<31)|(sum>>1))+sector[i];
        }else{
            for(u32 i=0;i<bytes;i+=4)if(get32(sector+i)!=sum)return false;
        }
    }
    u64 total=get64(header+72);
    u32 fat=get32(header+80),size=get32(header+84),heap=get32(header+88);
    u32 clusters=get32(header+92),root=get32(header+96),spc=1u<<header[109];
    u32 active=header[106]&1;
    if(total>count/factor||fat<24||(u64)fat+(u64)size*header[110]>heap||
       !clusters||clusters>0xfffffff5u||heap+(u64)clusters*spc>total||
       (u64)size*(bytes/4)<clusters+2ull||active>=header[110]||(header[106]&4))return false;
    *v=(Fat){.disk=d,.start=start,.sectors=total*factor,.fat=(u64)(fat+active*size)*factor,.root_cluster=root,
        .data=(u64)heap*factor,.clusters=clusters,.per_cluster=spc*factor,.bits=EXFAT,.cache_sector=UINT64_MAX,
        .bitmap_page=~0u,.label="USB"};
    return valid(v,root)&&metadata(v,active);
}
bool exfat_mount(Fat *v,Drive *d,u64 start,u64 count){
    if(!v||!d||start>=d->sectors||count>d->sectors-start)return false;
    Fat candidate;
    if(!boot_record(&candidate,d,start,count))return false;
    *v=candidate;
    return true;
}
static bool entry_set(Fat *v,const u8 *set,u32 entries,FatItem *f){
    const u8 *stream=set+32;
    u16 attr=get16(set+4),sum=0;
    if(entries<3||entries>MAX_SET||stream[0]!=0xc0||(stream[1]&~2)!=1||
       !stream[3]||(attr&~0x31)||entries!=2u+(stream[3]+14u)/15)return false;
    for(u32 i=0;i<entries*32;i++)if(i!=2&&i!=3)
        sum=(((u32)sum<<15)|(sum>>1))+set[i];
    if(sum!=get16(set+2))return false;
    u64 bytes=get64(stream+24),initialized=get64(stream+8);
    u32 first=get32(stream+20),size=v->per_cluster*512;
    bool folder=!!(attr&16),direct=!!(stream[1]&2);
    if(bytes>0xffffffffu||initialized>bytes||
       (folder&&(!bytes||bytes!=initialized||bytes%size))||
       (bytes?!valid(v,first):first||direct)||
       (bytes&&first==v->root_cluster)||bytes>(u64)v->clusters*size||
       (direct&&(bytes+size-1)/size>v->clusters-(first-2)))return false;
    u16 units[255];
    for(u32 i=2;i<entries;i++){
        const u8 *part=set+i*32;
        if(*part!=0xc1||part[1]!=0)return false;
        memcpy(units+(i-2)*15,part+2,30);
    }
    *f=(FatItem){.first=first,.bytes=bytes,.directory=folder,.contiguous=direct,.initialized=initialized};
    return name(units,stream[3],f->name,sizeof f->name);
}
int exfat_list(Fat *v,const FatItem *dir,FatItem *items,int capacity,bool *truncated){
    u32 cl=dir?dir->first:v->root_cluster;
    u32 seen[DIRECTORY_BUDGET],used=0;
    int budget=DIRECTORY_BUDGET,found=0;
    u32 left=dir?dir->bytes/512:~0u;
    u8 set[32*MAX_SET];
    u32 parts=0,total=0;
    v->cache_sector=UINT64_MAX;v->bitmap_page=~0u;
    while(cl&&left){
        if(!budget){*truncated=true;return found;}
        if(!allocated(v,cl))return -1;
        for(u32 i=0;i<used;i++)if(seen[i]==cl)return -1;
        seen[used++]=cl;
        for(u32 i=0;i<v->per_cluster&&left;i++,left--){
            if(!budget--){*truncated=true;return found;}
            u8 block[512];
            if(!read_at(v,location(v,cl)+i,1,block))return -1;
            for(int offset=0;offset<512;offset+=32){
                u8 *p=block+offset;
                if(!*p)return found;
                if(*p==0x85){
                    parts=0;total=(u32)p[1]+1;
                    if(total<3||total>MAX_SET)total=0;
                }
                if(!total)continue;
                memcpy(set+parts*32,p,32);
                if(++parts==total){
                    FatItem item;
                    total=parts=0;
                    if(!entry_set(v,set,(u32)set[1]+1,&item))continue;
                    if(found==capacity){*truncated=true;return found;}
                    items[found++]=item;
                }
            }
        }
        cl=dir&&dir->contiguous?(left?cl+1:0):linked(v,cl);
    }
    return (dir&&(cl||left))?-1:found;
}
bool exfat_begin(FatStream *s,Fat *v,const FatItem *item){
    u64 size=(u64)v->per_cluster*512;
    if(item->initialized>item->bytes||item->bytes>(u64)v->clusters*size||
       (item->bytes?!valid(v,item->first):item->first||item->contiguous))return false;
    if(item->contiguous&&(item->bytes+size-1)/size>v->clusters-(item->first-2))return false;
    v->cache_sector=UINT64_MAX;v->bitmap_page=~0u;
    *s=(FatStream){.v=v,.cluster=item->first,.left=item->bytes,
                   .initialized=item->initialized,.contiguous=item->contiguous};
    return true;
}
static bool read_bytes(Fat *v,u32 cluster,u32 offset,u8 *dest,u32 length){
    u64 base=location(v,cluster);
    while(length){
        u64 sector=base+offset/512;
        u32 n;
        if((offset&511)||length<512){
            u8 buffer[512];
            if(!read_at(v,sector,1,buffer))return false;
            n=min(length,512-(offset&511));memcpy(dest,buffer+(offset&511),n);
        }else{
            n=length&~511u;
            if(!read_at(v,sector,n/512,dest))return false;
        }
        offset+=n;dest+=n;length-=n;
    }
    return true;
}
bool exfat_read(FatStream *s,u8 *dest,u32 length){
    Fat *v=s->v;
    u32 size=v->per_cluster*512;
    while(length){
        if(!allocated(v,s->cluster)||s->within>=size)return false;
        u32 take=min(length,size-s->within),data=min(take,s->initialized);
        if(data&&!read_bytes(v,s->cluster,s->within,dest,data))return false;
        if(take>data)memset(dest+data,0,take-data);
        s->initialized-=data;s->left-=take;s->within+=take;
        dest+=take;length-=take;
        if(s->within==size||!s->left){
            s->within=0;
            s->cluster=s->contiguous?(s->left?s->cluster+1:0):linked(v,s->cluster);
            if(s->left?!valid(v,s->cluster):s->cluster!=0)return false;
        }
    }
    return true;
}
