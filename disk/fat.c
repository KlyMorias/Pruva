/* Bounded FAT16 and FAT32 reader. All disk offsets in this file are
 * relative to an already range-checked volume except in fat_find(). */
#include "backup_private.h"
#include "input.h"
#include "exfat.h"

static u16 rd16(const u8 *p){u16 n;memcpy(&n,p,2);return n;}
static u32 rd32(const u8 *p){u32 n;memcpy(&n,p,4);return n;}
static u64 rd64(const u8 *p){u64 n;memcpy(&n,p,8);return n;}
static bool valid(const Fat *v,u32 cl){
    return cl>=2&&cl<v->clusters+2&&cl<(v->bits==16?0xfff0u:0x0ffffff0u);
}
static bool read_range(Fat *v,u64 off,u32 n,void *to){
    return off<v->sectors&&n<=v->sectors-off&&disk_read(v->disk,v->start+off,n,to);
}
bool fat_mount(Fat *v,Drive *d,u64 start,u64 count){
    u8 b[512];
    if(!v||!d||!count||start>=d->sectors||count>d->sectors-start||
       !disk_read(d,start,1,b)||rd16(b+510)!=0xaa55)return false;
    if(!memcmp(b+3,"EXFAT   ",8))return exfat_mount(v,d,start,count);
    u32 bytes=rd16(b+11);
    if(bytes<512||bytes>4096||(bytes&(bytes-1)))return false;
    u32 factor=bytes/512;
    u32 spc=b[13],reserved=rd16(b+14),nf=b[16],entries=rd16(b+17);
    u32 total=rd16(b+19),sz=rd16(b+22);
    if(!total)total=rd32(b+32);
    if(!sz)sz=rd32(b+36);
    if(!spc||spc>128||(spc&(spc-1))||!reserved||!nf||nf>2||!sz||total>count/factor)return false;
    u32 roots=(entries*32+bytes-1)/bytes;
    u64 first=reserved+(u64)sz*nf+roots;
    if(first>=total)return false;
    u32 clusters=(total-first)/spc;
    if(clusters<4085||clusters>0x0fffffee)return false;
    int bits=clusters<65525?16:32;
    if((u64)sz*bytes<(clusters+2ull)*(bits/8))return false;
    u32 root=0,index=0;
    if(bits==32){
        if(entries||rd16(b+22)||rd16(b+42))return false;
        root=rd32(b+44)&0x0fffffff;
        if(root<2||root>=clusters+2)return false;
        if(b[40]&128){index=b[40]&15;if(index>=nf)return false;}
    }else if(!entries||(entries%16)||!rd16(b+22))return false;
    *v=(Fat){.disk=d,.start=start,.sectors=(u64)total*factor,.fat=(u64)(reserved+index*sz)*factor,
        .root_dir=(first-roots)*factor,.root_sectors=roots*factor,.root_cluster=root,.data=first*factor,
        .clusters=clusters,.per_cluster=spc*factor,.bits=bits,.cache_sector=UINT64_MAX};
    const u8 *label=b+(bits==16?43:71);
    int k=0;
    for(int i=0;i<11&&label[i];i++)v->label[k++]=(label[i]>=32&&label[i]<127)?label[i]:'?';
    while(k&&v->label[k-1]==' ')k--;
    v->label[k]=0;
    if(!k||!strcmp(v->label,"NO NAME"))COPY(v->label,"USB");
    return true;
}
static bool gpt_find(Fat *v,Drive *d,u32 factor){
    static const u8 basic[16]={0xa2,0xa0,0xd0,0xeb,0xe5,0xb9,0x33,0x44,0x87,0xc0,0x68,0xb6,0xb7,0x26,0x99,0xc7};
    u8 h[4096],t[16384];
    if(!disk_read(d,factor,factor,h)||memcmp(h,"EFI PART",8)||rd64(h+24)!=1)return false;
    u32 len=rd32(h+12),sum=rd32(h+16),n=rd32(h+80);
    memset(h+16,0,4);
    if(len<92||len>512*factor||crc32(h,len)!=sum||n<1||n>128||rd32(h+84)!=128)return false;
    u64 table=rd64(h+72),low=rd64(h+40),high=rd64(h+48);
    if(table<2||table>low||low>high||high>=d->sectors/factor||(low-table)*factor<(n+3)/4||
       !disk_read(d,table*factor,(n+3)/4,t)||crc32(t,n*128)!=rd32(h+88))return false;
    for(u32 i=0;i<n;i++){
        const u8 *e=t+128*i;
        if(memcmp(e,basic,16))continue;
        u64 a=rd64(e+32),z=rd64(e+40);
        if(a>=low&&z>=a&&z<=high&&fat_mount(v,d,a*factor,(z-a+1)*factor))return true;
    }
    return false;
}
bool fat_find(Fat *v,Drive *d){
    u8 b[512];
    if(!d||!disk_read(d,0,1,b)||rd16(b+510)!=0xaa55)return false;
    u32 bytes=d->logical_bytes?d->logical_bytes:512;
    if(bytes<512||bytes>4096||(bytes&(bytes-1)))return false;
    u32 factor=bytes/512;
    if(fat_mount(v,d,0,d->sectors))return true;
    for(int i=0;i<4;i++){
        const u8 *e=b+446+16*i;
        if(e[4]==0xee)return gpt_find(v,d,factor);
        switch(e[4]){
            case 0x04:case 0x06:case 0x07:case 0x0b:case 0x0c:case 0x0e:
                if(rd32(e+8)&&fat_mount(v,d,(u64)rd32(e+8)*factor,(u64)rd32(e+12)*factor))return true;
        }
    }
    return false;
}
static u64 cluster_start(const Fat *v,u32 cl){return v->data+(u64)(cl-2)*v->per_cluster;}
/* Zero signals EOC. UINT32_MAX signals an invalid or unreadable link. */
static u32 next(Fat *v,u32 cl){
    if(!valid(v,cl))return ~0u;
    u32 byte=cl*(v->bits/8);
    u64 at=v->fat+(byte>>9);
    if(at!=v->cache_sector){
        v->cache_sector=UINT64_MAX;
        if(!read_range(v,at,1,v->cache))return ~0u;
        v->cache_sector=at;
    }
    u8 *p=v->cache+(byte&511);
    u32 n=v->bits==16?rd16(p):rd32(p)&0x0fffffff;
    if(n>=(v->bits==16?0xfff8u:0x0ffffff8u))return 0;
    return valid(v,n)&&n!=cl?n:~0u;
}
typedef struct {u16 part[260];u8 seq,sum;bool active;} LongName;
static void append_part(LongName *s,const u8 *e){
    u8 order=e[0]&31;
    if((e[0]&0xa0)||!order||order>20||e[12]||rd16(e+26)){s->active=false;return;}
    if(e[0]&64){
        memset(s,0,sizeof *s);s->seq=order;s->sum=e[13];s->active=true;
    }
    if(!s->active||s->seq!=order||e[13]!=s->sum){s->active=false;return;}
    static const u8 pos[]={1,3,5,7,9,14,16,18,20,22,24,28,30};
    s->seq--;
    for(int i=0;i<13;i++)s->part[s->seq*13+i]=rd16(e+pos[i]);
}
static bool long_name(const LongName *s,const u8 *e,char *out){
    if(!s->active||s->seq)return false;
    u8 sum=0;
    for(int i=0;i<11;i++)sum=((sum>>1)|(sum<<7))+e[i];
    if(sum!=s->sum)return false;
    int n=0;
    for(int i=0;i<260&&s->part[i];i++){
        u32 c=s->part[i];
        if(c>=0xd800&&c<=0xdbff){
            if(++i>=260||s->part[i]<0xdc00||s->part[i]>0xdfff)return false;
            c=0x10000+((c-0xd800)<<10)+(s->part[i]-0xdc00);
        }else if((c>=0xdc00&&c<=0xdfff)||c==0xffff)return false;
        if((c>=0x202a&&c<=0x202e)||(c>=0x2066&&c<=0x2069))return false;
        char a[4];int len=utf8_write(a,c);
        if(n+len>=FS_NAME)return false;
        memcpy(out+n,a,len);n+=len;
    }
    out[n]=0;return valid_name(out);
}
static bool short_name(const u8 *e,char *out){
    int n=0;
    for(int i=0;i<11;i++){
        u8 ch=e[i];
        if(ch==' ')continue;
        if(i==8)out[n++]='.';
        if(ch>='A'&&ch<='Z'&&(e[12]&(i<8?8:16)))ch+=32;
        out[n++]=(ch>=32&&ch<=126)?ch:'_';
    }
    out[n]=0;return valid_name(out);
}
int fat_list(Fat *v,const FatItem *folder,FatItem *items,int capacity,bool *truncated){
    if(!v||!items||!truncated||capacity<1||capacity>FAT_LIST_MAX)return -1;
    *truncated=false;
    if(folder&&(!folder->directory||!folder->first))return -1;
    if(v->bits==EXFAT)return exfat_list(v,folder,items,capacity,truncated);
    u32 dir=folder?folder->first:0;
    u32 cl=dir?dir:v->root_cluster;
    bool fixed=!dir&&v->bits==16;
    LongName lfn={0};int found=0;
    u8 b[512];
    /* The directory budget is absolute, including deleted/hidden entries.
     * A malformed chain cannot force an unbounded scan. */
    int budget=512;
    v->cache_sector=UINT64_MAX;
    do{
        if(!fixed&&!valid(v,cl))return -1;
        u64 at=fixed?v->root_dir:cluster_start(v,cl);
        u32 n=fixed?v->root_sectors:v->per_cluster;
        for(u32 j=0;j<n;j++){
            if(!budget--){*truncated=true;return found;}
            if(!read_range(v,at+j,1,b))return -1;
            for(int i=0;i<512;i+=32){
                const u8 *e=b+i;
                if(!*e)return found;
                if(*e==0xe5){lfn.active=false;continue;}
                if(e[11]==15){append_part(&lfn,e);continue;}
                if(*e=='.'||(e[11]&0xce)){lfn.active=false;continue;}
                FatItem item={.first=rd16(e+26),.bytes=rd32(e+28),.directory=!!(e[11]&16)};
                if(v->bits==32)item.first|=(u32)(rd16(e+20)&4095)<<16;
                bool named=long_name(&lfn,e,item.name)||short_name(e,item.name);
                lfn.active=false;
                if(!named||((item.directory||item.bytes)&&!valid(v,item.first)))continue;
                if(found==capacity){*truncated=true;return found;}
                items[found++]=item;
            }
        }
        if(fixed)return found;
        cl=next(v,cl);
    }while(cl);
    return found;
}
static bool stream_begin(FatStream *s,Fat *v,const FatItem *item,u32 limit){
    if(!s||!v||!v->per_cluster||!item||item->directory||item->bytes>limit)return false;
    if(v->bits==EXFAT)return exfat_begin(s,v,item);
    if(
       item->bytes>(u64)v->clusters*v->per_cluster*512||
       (item->bytes?!valid(v,item->first):item->first!=0))return false;
    v->cache_sector=UINT64_MAX;
    *s=(FatStream){.v=v,.cluster=item->first,.left=item->bytes};
    return true;
}
bool fat_stream_begin(FatStream *s,Fat *v,const FatItem *item){
    return stream_begin(s,v,item,FS_FILE_LIMIT);
}
bool fat_backup_begin(FatStream *s,Fat *v,const FatItem *item){
    return item&&item->bytes&&item->bytes%FS_CHUNK==0&&stream_begin(s,v,item,PVB_LIMIT);
}
/* Staged copies are normally read in 64 KiB chunks. A single cluster
 * may exceed that, and a consumer may split even a sector across calls. */
static bool read_fragment(Fat *v,u64 at,u32 skip,u8 *dest,u32 length){
    u8 temp[512];
    if(skip){
        u32 n=min(length,512-skip);
        if(!read_range(v,at++,1,temp))return false;
        memcpy(dest,temp+skip,n);length-=n;dest+=n;
    }
    u32 full=length/512;
    if(full&&!read_range(v,at,full,dest))return false;
    if(length&511){
        if(!read_range(v,at+full,1,temp))return false;
        memcpy(dest+full*512,temp,length&511);
    }
    return true;
}
bool fat_stream_read(void *stream,u8 *dest,u32 bytes_to_read){
    FatStream *s=stream;
    if(!s||!s->v||!dest||bytes_to_read>s->left)return false;
    if(s->v->bits==EXFAT)return exfat_read(s,dest,bytes_to_read);
    Fat *v=s->v;
    u32 left=bytes_to_read,cl=s->cluster,offset=s->within;
    u32 size=v->per_cluster*512;
    while(left){
        if(!valid(v,cl)||offset>=size)return false;
        u64 at=cluster_start(v,cl)+offset/512;
        u32 bytes=min(left,size-offset);
        bool final=s->left==bytes_to_read;
        if(bytes<size-offset&&!final){
            if(!read_fragment(v,at,offset&511,dest,bytes))return false;
            offset+=bytes;left-=bytes;break;
        }
        u32 after=next(v,cl);
        /* Coalesce adjacent whole clusters and an optional final tail
         * without advancing past the unconsumed part of the next one. */
        while(left>bytes&&after==cl+1&&bytes+size<=IO_SECTORS*512&&
              (left-bytes>=size||final)){
            cl=after;after=next(v,cl);
            bytes+=min(left-bytes,size);
        }
        if((final&&bytes==left)?after!=0:!valid(v,after))return false;
        if(!read_fragment(v,at,offset&511,dest,bytes))return false;
        dest+=bytes;left-=bytes;cl=after;offset=0;
    }
    s->cluster=cl;s->within=offset;s->left-=bytes_to_read;
    return s->left?valid(v,cl):cl==0;
}
bool fat_read(Fat *v,const FatItem *item,u8 *dest,u32 limit){
    FatStream s;
    return item&&item->bytes<=limit&&item->bytes<=EXCHANGE_LIMIT&&
        fat_stream_begin(&s,v,item)&&fat_stream_read(&s,dest,item->bytes);
}
/* Choose a legal, non-overwriting name for the FAT16 exchange partition.
 * Compare both VFAT and 8.3 spellings. Alias collisions in either direction
 * can otherwise give different clients a different view of the same file. */
static bool same_name(const char *a,const char *b){
    while(*a&&*b)if(lower_ch(utf8_next(&a))!=lower_ch(utf8_next(&b)))return false;
    return !*a&&!*b;
}
bool fat_occupied(const u8 *root,int entries,const char *name){
    LongName lfn={0};
    char text[FS_NAME];
    for(int i=0;i<entries;i++){
        const u8 *e=root+i*32;
        if(!e[0])break;
        if(e[0]==0xe5){lfn.active=false;continue;}
        if(e[11]==15){append_part(&lfn,e);continue;}
        if(long_name(&lfn,e,text)&&same_name(name,text))return true;
        if(short_name(e,text)&&same_name(name,text))return true;
        lfn.active=false;
    }
    return false;
}
static int utf16(const char *name,u16 *units){
    int n=0;
    while(*name){
        u32 c=utf8_next(&name);
        if(c>0xffff){
            c-=0x10000;
            units[n++]=0xd800+(c>>10);
            units[n++]=0xdc00+(c&1023);
        }else units[n++]=c;
    }
    return n;
}
static bool reserved_dos(const char *name){
    char word[8];int i=0;
    while(name[i]&&name[i]!='.'&&name[i]!=' '&&i<6){word[i]=name[i];i++;}
    word[i]=0;
    if(same_name(word,"aux")||same_name(word,"nul")||same_name(word,"con")||same_name(word,"prn"))return true;
    if(i==4&&word[3]>='1'&&word[3]<='9'){
        word[3]=0;
        return same_name(word,"com")||same_name(word,"lpt");
    }
    return false;
}
int fat_portable_name(const u8 *root,int entries,const char *source,const char *ext,char out[FS_NAME]){
    if(!valid_name(source)||!ext||strlen(ext)!=3)return 0;
    char stem[FS_NAME+2]={0},tail[16]={0},end[32];
    int len=0;
    if(reserved_dos(source))stem[len++]='_';
    const char *p=source;
    while(*p){
        u32 c=utf8_next(&p);
        if(c=='<'||c=='>'||c==':'||c=='"'||c=='|'||c=='?'||c=='*'||
           (c>=0x202a&&c<=0x202e)||(c>=0x2066&&c<=0x2069)||c==0xffff)c='_';
        len+=utf8_write(stem+len,c);
    }
    while(len&&(stem[len-1]==' '||stem[len-1]=='.'))stem[--len]=0;
    int dot=len;
    for(int i=len-1;i>0;i--)if(stem[i]=='.'){dot=i;break;}
    const char *suffix=same_name(ext,"fla")?"flac":same_name(ext,"xls")?"xlsx":same_name(ext,"doc")?"docx":ext;
    bool preserve=dot<len&&(same_name(stem+dot+1,suffix)||
        (same_name(ext,"jpg")&&same_name(stem+dot+1,"jpeg"))||
        (same_name(ext,"bin")&&len-dot<(int)sizeof tail));
    if(preserve)COPY(tail,stem+dot);
    else{
        FMT(tail,".%s",suffix);
        for(int i=1;tail[i];i++)if(tail[i]>='A'&&tail[i]<='Z')tail[i]+=32;
    }
    len=dot;stem[len]=0;
    if(!len){COPY(stem,"Dosya");len=5;}
    for(int k=1;k<=entries*2+2;k++){
        if(k==1)COPY(end,tail);else FMT(end," (%d)%s",k,tail);
        int n=strlen(end);
        while(len+n>=FS_NAME){len=prev_char(stem,len);stem[len]=0;}
        fmt(out,FS_NAME,"%s%s",stem,end);
        if(!fat_occupied(root,entries,out)){
            u16 u[FS_NAME];
            return (utf16(out,u)+12)/13;
        }
    }
    return 0;
}
bool fat_write_long(u8 *entries,int parts,const char *name,const char *alias){
    if(!valid_name(name)||!alias||parts<1||parts>(FS_NAME+12)/13)return false;
    u16 units[FS_NAME];
    int size=utf16(name,units);
    if((size+12)/13!=parts)return false;
    u8 sum=0;
    for(int i=0;i<11;i++)sum=((sum>>1)|(sum<<7))+(u8)alias[i];
    static const u8 places[]={1,3,5,7,9,14,16,18,20,22,24,28,30};
    for(int j=0;j<parts;j++){
        int n=parts-j;
        u8 *e=entries+j*32;
        memset(e,0,32);e[0]=n|(j?0:0x40);e[11]=15;e[13]=sum;
        for(int k=0;k<13;k++){
            int i=(n-1)*13+k;
            u16 c=i<size?units[i]:i==size?0:0xffff;
            memcpy(e+places[k],&c,2);
        }
    }
    return true;
}
