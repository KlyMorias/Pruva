/* RFC 1950, 1951 and 1952 decoder for Pruva. Only a single gzip member
 * is allowed. Both callers impose a byte limit before decoding the stream. */
#include "inflate.h"
enum { WINDOW=32768, MASK=WINDOW-1 };
typedef struct {
    u32 value,limit,written;
    int count;
    bool bad,adler;
    u32 sum_a,sum_b;
    ReadByte read;
    void *source;
    WriteBlock sink;
    void *destination;
    u8 history[WINDOW];
} Stream;
typedef struct {
    u16 count[16],symbols[288];
    int largest;
} Tree;
static u32 bits(Stream *s,int n){
    if(s->bad)return 0;
    while(s->count<n){
        int b=s->read(s->source);
        if(b<0||b>255){s->bad=true;return 0;}
        s->value|=(u32)b<<s->count;
        s->count+=8;
    }
    u32 v=s->value&((1u<<n)-1);
    s->value>>=n;s->count-=n;return v;
}
static bool send_block(Stream *s,u32 count){
    if(s->adler){
        for(u32 i=0;i<count;i++){
            s->sum_a+=s->history[i];
            if(s->sum_a>=65521)s->sum_a-=65521;
            s->sum_b+=s->sum_a;
            if(s->sum_b>=65521)s->sum_b-=65521;
        }
    }
    return s->sink(s->destination,s->history,count);
}
static bool put(Stream *s,u8 value){
    if(s->bad||s->written>=s->limit)return false;
    s->history[s->written&MASK]=value;
    return (++s->written&MASK)!=0||send_block(s,WINDOW);
}
static bool build(Tree *t,const u8 *length,int n,bool codes,bool empty_ok){
    memset(t,0,sizeof *t);
    if(n<1||n>288)return false;
    for(int i=0;i<n;i++){
        if(length[i]>15)return false;
        if(length[i]){
            t->count[length[i]]++;
            t->largest=max(t->largest,length[i]);
        }
    }
    if(!t->largest)return empty_ok;
    int available=1;
    u16 start[16]={0};
    for(int i=1;i<=15;i++){
        available=2*available-t->count[i];
        if(available<0)return false;
        start[i]=start[i-1]+t->count[i-1];
    }
    if(available&&(codes||t->largest!=1))return false;
    for(int i=0;i<n;i++)if(length[i])t->symbols[start[length[i]]++]=i;
    return true;
}
static int decode(Stream *s,const Tree *t){
    int code=0,first=0,offset=0;
    for(int i=1;i<=t->largest;i++){
        code=code*2+(int)bits(s,1);
        if(s->bad)return -1;
        int delta=code-first;
        if(delta>=0&&delta<t->count[i])return t->symbols[offset+delta];
        first=2*(first+t->count[i]);
        offset+=t->count[i];
    }
    return -1;
}
static bool tables(Stream *s,Tree *literal,Tree *distance,int kind){
    u8 lens[320]={0};
    if(kind==1){
        for(int i=0;i<288;i++)lens[i]=i<144?8:i<256?9:i<280?7:8;
        memset(lens+288,5,32);
        return build(literal,lens,288,false,false)&&build(distance,lens+288,32,false,false);
    }
    static const u8 order[]={16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
    int nl=257+bits(s,5),nd=1+bits(s,5),nc=4+bits(s,4);
    if(nl>286||nd>32)return false;
    u8 len[19]={0};
    for(int i=0;i<nc;i++)len[order[i]]=bits(s,3);
    Tree packed;
    if(s->bad||!build(&packed,len,19,true,false))return false;
    for(int i=0;i<nl+nd;){
        int k=decode(s,&packed),num=1;
        if(k<0)return false;
        if(k==16){
            if(!i)return false;
            num=3+bits(s,2);k=lens[i-1];
        }else if(k==17){num=3+bits(s,3);k=0;}
        else if(k==18){num=11+bits(s,7);k=0;}
        if(s->bad||num>nl+nd-i)return false;
        memset(lens+i,k,num);i+=num;
    }
    return lens[256]&&build(literal,lens,nl,false,false)&&build(distance,lens+nl,nd,false,true);
}
static bool compressed(Stream *s,int kind){
    static const u16 lengths[]={3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
    Tree lit,dist;
    if(!tables(s,&lit,&dist,kind))return false;
    for(;;){
        int token=decode(s,&lit);
        if(token<0||token>285)return false;
        if(token<256){if(!put(s,token))return false;continue;}
        if(token==256)return true;
        int k=token-257;
        int n=lengths[k]+bits(s,k<8||k==28?0:k/4-1);
        int d=decode(s,&dist);
        if(d<0||d>29)return false;
        int extra=max(0,d/2-1);
        u32 distance=d<4?d+1u:(((2u+(d&1))<<extra)+1+bits(s,extra));
        if(s->bad||distance>WINDOW||distance>s->written)return false;
        for(int i=0;i<n;i++)if(!put(s,s->history[(s->written-distance)&MASK]))return false;
    }
}
static bool expand(Stream *s){
    bool final;
    do{
        final=bits(s,1);
        int kind=bits(s,2);
        if(s->bad||kind==3)return false;
        if(!kind){
            s->count=0;s->value=0;
            u32 n=bits(s,16),inverse=bits(s,16);
            if(s->bad||(n^inverse)!=65535||n>s->limit-s->written)return false;
            while(n--)if(!put(s,bits(s,8)))return false;
        }else if(!compressed(s,kind))return false;
    }while(!final);
    u32 remain=s->written&MASK;
    s->count=0;s->value=0;
    return !s->bad&&(!remain||send_block(s,remain));
}
static bool zlib_read(ReadByte read,void *input,WriteBlock write,void *output,u32 expected,u32 *actual){
    if(!read||!write)return false;
    int cmf=read(input),flg=read(input);
    if(cmf<0||cmf>0x78||flg<0||flg>255||(cmf&15)!=8||((cmf<<8)+flg)%31||(flg&0x20))return false;
    Stream s={.read=read,.source=input,.sink=write,.destination=output,
              .limit=expected,.sum_a=1,.adler=true};
    if(!expand(&s)||(!actual&&s.written!=expected))return false;
    u32 adler=0;
    for(int i=0;i<4;i++)adler=adler*256+bits(&s,8);
    if(s.bad||adler!=(s.sum_b<<16|s.sum_a)||read(input)!=-1)return false;
    if(actual)*actual=s.written;
    return true;
}
bool zlib_stream(ReadByte read,void *input,WriteBlock write,void *output,u32 expected){
    return zlib_read(read,input,write,output,expected,NULL);
}
typedef struct {const u8 *ptr,*end;u8 *dest;} Span;
static int next_byte(void *p){
    Span *s=p;return s->ptr<s->end?*s->ptr++:-1;
}
static bool append(void *p,const u8 *data,u32 n){
    Span *s=p;memcpy(s->dest,data,n);s->dest+=n;return true;
}
bool zlib_unpack(const u8 *src,u32 bytes,u8 *out,u32 capacity,u32 *written){
    if(!src||!out||!written||bytes<6)return false;
    Span span={src,src+bytes,out};
    *written=0;
    return zlib_read(next_byte,&span,append,&span,capacity,written);
}
static u32 get32(const u8 *p){u32 n;memcpy(&n,p,4);return n;}
bool gunzip(const u8 *src,u32 n,u8 *out,u32 capacity,u32 *written){
    if(!src||!out||!written||n<18||memcmp(src,"\x1f\x8b\x08",3)||(src[3]&0xe0))return false;
    u32 flags=src[3],i=10,last=n-8,size=get32(src+n-4);
    if(size>capacity)return false;
    if(flags&4){
        if(last-i<2)return false;
        i+=2+src[i]+(src[i+1]<<8);
        if(i>=last)return false;
    }
    for(u32 bit=8;bit<=16;bit<<=1)if(flags&bit){
        while(i<last&&src[i])i++;
        if(i++>=last)return false;
    }
    if(flags&2){
        if(last-i<2||(crc32(src,i)&65535)!=(u32)(src[i]|src[i+1]<<8))return false;
        i+=2;
    }
    Span b={src+i,src+last,out};
    Stream s={.read=next_byte,.source=&b,.sink=append,.destination=&b,.limit=size};
    if(!expand(&s)||b.ptr!=b.end||s.written!=size||crc32(out,size)!=get32(src+last))return false;
    *written=size;return true;
}
bool inflate_raw(const u8 *source,u32 bytes,u8 *output,u32 expected){
    if(!source||!bytes||!output)return false;
    Span stream={source,source+bytes,output};
    Stream s={.read=next_byte,.source=&stream,.sink=append,.destination=&stream,.limit=expected};
    return expand(&s)&&s.written==expected&&stream.ptr==stream.end;
}
