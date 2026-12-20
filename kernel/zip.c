/* Single-volume ZIP32 with bounded UTF-8 paths. Check BOTH names, flags,
 * methods, sizes and record intervals before exposing even one member.
 * Host attributes cannot create links or devices in PruvaFS. */
#include "zip.h"
#include "inflate.h"
#include "input.h"
enum { CENTRAL=0x02014b50, LOCAL=0x04034b50, END=0x06054b50, DESCRIPTOR=0x08074b50 };
static const char bad[]="ZIP dizini geçersiz veya dosya eksik.";
static const char unsupported[]="Bu ZIP türü desteklenmiyor. Şifresiz ZIP32 ve Deflate kullan.";
static const char bad_path[]="Geçersiz, yinelenen veya çakışan bir dosya yolu var.";
static const char large[]="ZIP sınırı aşıldı. En çok 128 öğe, 8 MiB dosya ve 24 MiB toplam.";
static u16 word(const u8 *p){return p[0]|(p[1]<<8);}
static u32 dword(const u8 *p){return word(p)|((u32)word(p+2)<<16);}
static void put16(u8 *p,u16 v){p[0]=(u8)v;p[1]=v>>8;}
static void put32(u8 *p,u32 v){put16(p,v);put16(p+2,v>>16);}

static bool valid_path(const char *s){
    int n=0;
    while(n<ZIP_PATH&&s[n])n++;
    if(!n||n==ZIP_PATH)return false;
    int parts=1;
    for(const char *q=s;;){
        const char *first=q;
        if(*q==' '||!*q)return false;
        while(*q&&*q!='/'){
            u32 c=utf8_next(&q);
            if(c<32||(c>=127&&c<=159)||c==0xfffd||c==92||c==':'||c==0xfeff||
               (c>=0x202a&&c<=0x202e)||(c>=0x2066&&c<=0x2069)||c==0x200f||c==0x200e)return false;
        }
        if(q==first||q-first>=72||q[-1]=='.'||q[-1]==' ')return false;
        if(!*q)return true;
        q++;
        if(++parts>ZIP_DEPTH)return false;
    }
}
static bool collide(const ZipEntry *x,const ZipEntry *y){
    const char *p=x->path,*q=y->path;
    while(*p&&*q)if(lower_ch(utf8_next(&p))!=lower_ch(utf8_next(&q)))return false;
    if(!*p&&!*q)return true;
    return !*p?(*q=='/'&&!x->folder):(*p=='/'&&!y->folder);
}
static const char *check_entry(ZipIndex *z,int i){
    ZipEntry *e=&z->entries[i];
    if(!valid_path(e->path))return bad_path;
    if(e->size>ZIP_FILE||e->size>ZIP_TOTAL-z->total)return large;
    if(e->folder&&(e->size||e->checksum))return bad;
    for(int k=0;k<i;k++)if(collide(z->entries+k,e))return bad_path;
    z->total+=e->size;
    return NULL;
}
static bool extra_ok(const u8 *p,u32 n){
    while(n){
        if(n<4)return false;
        u16 tag=word(p),length=word(p+2);
        if(tag==1||tag==0x9901||length>n-4)return false;
        p+=4+length;n-=4+length;
    }
    return true;
}
static bool sizes(const u8 *p,const ZipEntry *e){
    return dword(p)==e->checksum&&dword(p+4)==e->packed&&dword(p+8)==e->size;
}
static bool local(const u8 *data,u32 limit,const u8 *central,ZipEntry *e){
    if(limit<30||e->local>limit-30)return false;
    const u8 *p=data+e->local;
    int n=word(p+26),extra=word(p+28),flags=word(p+6);
    if(dword(p)!=LOCAL||word(p+4)!=word(central+6)||flags!=word(central+8)||
       word(p+8)!=e->method||n!=word(central+28))return false;
    e->offset=e->local+30+n+extra;
    if(e->offset>limit||e->packed>limit-e->offset||memcmp(p+30,central+46,n)||
        !extra_ok(p+30+n,extra))return false;
    e->end=e->offset+e->packed;
    if(flags&8){
        if(!sizes(p+14,e)&&(dword(p+14)||dword(p+18)||dword(p+22)))return false;
        if(limit-e->end<12)return false;
        const u8 *d=data+e->end;
        if(!sizes(d,e)){
            if(limit-e->end<16||dword(d)!=DESCRIPTOR||!sizes(d+4,e))return false;
            e->end+=4;
        }
        e->end+=12;
        return true;
    }
    return sizes(p+14,e);
}
const char *zip_index(ZipIndex *z,const u8 *data,u32 n){
    if(!z||!data||n<22)return bad;
    if(n>ZIP_LIMIT)return large;
    memset(z,0,sizeof *z);
    int end=n-22,first=max(0,end-65535);
    while(end>=first){
        if(dword(data+end)==END&&end+22u+word(data+end+20)==n)break;
        end--;
    }
    if(end<first)return bad;
    const u8 *eocd=data+end;
    if(dword(eocd+4)||word(eocd+8)!=word(eocd+10))return unsupported;
    u32 start=dword(eocd+16),at=start;
    if(start>(u32)end||dword(eocd+12)!=(u32)end-start)return bad;
    int count=word(eocd+10);
    if(count>ZIP_ENTRIES)return large;
    for(int i=0;i<count;i++){
        if((u32)end-at<46||dword(data+at)!=CENTRAL)return bad;
        const u8 *p=data+at;
        int len=word(p+28),extra=word(p+30),comment=word(p+32),flags=word(p+8);
        if(!len||len>ZIP_PATH||word(p+34)||at+46+len+extra+comment>(u32)end)return bad;
        if(flags&~0x80e||word(p+6)>20||!extra_ok(p+46+len,extra))return unsupported;
        ZipEntry *e=z->entries+i;
        e->time=word(p+12);e->date=word(p+14);
        e->local=dword(p+42);e->checksum=dword(p+16);e->packed=dword(p+20);e->size=dword(p+24);
        e->method=word(p+10);
        if(e->method!=0&&e->method!=8)return unsupported;
        if(!e->method&&e->size!=e->packed)return bad;
        e->folder=p[46+len-1]=='/';
        int chars=len-e->folder;
        if(!chars||chars>=ZIP_PATH)return bad_path;
        for(int q=0;q<chars;q++)if(!p[46+q])return bad_path;
        memcpy(e->path,p+46,chars);e->path[chars]=0;
        int mode=(dword(p+38)>>28)&15;
        if((p[5]==3||p[5]==19)&&mode&&mode!=(e->folder?4:8))return unsupported;
        if(!e->folder&&(dword(p+38)&16))return bad_path;
        const char *err=check_entry(z,i);
        if(err)return err;
        if(!local(data,start,p,e))return bad;
        for(int k=0;k<i;k++){
            ZipEntry *prev=z->entries+k;
            if(e->local<prev->end&&prev->local<e->end)return bad;
        }
        if(e->folder&&e->method==8){
            u8 dummy;
            if(!inflate_raw(data+e->offset,e->packed,&dummy,0))return bad;
        }
        at+=46+len+extra+comment;
    }
    if(at!=(u32)end)return bad;
    z->count=count;z->bytes=n;
    return NULL;
}
bool zip_unpack(const ZipIndex *z,int item,const u8 *src,u32 n,u8 *out,u32 capacity){
    if(!z||item<0||item>=z->count||item>=ZIP_ENTRIES||!src||!out||z->bytes!=n)return false;
    const ZipEntry *e=z->entries+item;
    if(e->offset>n||e->packed>n-e->offset||e->size>capacity||e->size>ZIP_FILE)return false;
    if(e->method==0){
        if(e->size!=e->packed)return false;
        if(e->size)memcpy(out,src+e->offset,e->size);
    }else if(e->method!=8||!inflate_raw(src+e->offset,e->packed,out,e->size))return false;
    return crc32(out,e->size)==e->checksum;
}
static void write_record(u8 *p,ZipEntry *e,bool central){
    int n=strlen(e->path);
    int header=central?46:30;
    memset(p,0,header);
    put32(p,central?CENTRAL:LOCAL);
    u8 *q=p;
    if(central){
        put16(p+4,20);
        put32(p+38,e->folder?0x10:0x20);
        put32(p+42,e->local);
        q+=2;
    }
    put16(q+4,20);put16(q+6,0x800); /* name is UTF-8 */
    put16(q+8,e->method);put16(q+10,e->time);put16(q+12,e->date?e->date:33);
    put32(q+14,e->checksum);put32(q+18,e->packed);put32(q+22,e->size);
    put16(q+26,n+e->folder);
    memcpy(p+header,e->path,n);
    if(e->folder)p[header+n]='/';
}
const char *zip_pack(ZipIndex *z,ZipInput input,void *context,u8 *out,u32 cap){
    if(!z||!input||!out||z->count<0||z->count>ZIP_ENTRIES||cap<22)return bad;
    if(cap>ZIP_LIMIT)cap=ZIP_LIMIT;
    z->total=z->bytes=0;
    u32 needed=22;
    for(int i=0;i<z->count;i++){
        ZipEntry *e=z->entries+i;
        e->checksum=e->packed=e->method=0;
        const char *err=check_entry(z,i);
        if(err)return err;
        needed+=76+2*(strlen(e->path)+e->folder);
    }
    if(needed>cap)return large;
    u32 pos=0,space=cap-needed;
    for(int i=0;i<z->count;i++){
        ZipEntry *e=z->entries+i;
        e->local=pos;pos+=30+strlen(e->path)+e->folder;e->offset=pos;
        if(e->size){
            const u8 *p=input(context,i);
            if(!p)return "Kaynak dosya okunamadı.";
            e->checksum=crc32(p,e->size);
            if(e->size>=8&&(i!=0||strcmp(e->path,"mimetype"))){
                e->packed=deflate_raw(p,e->size,out+pos,min(space,e->size-1));
                if(e->packed)e->method=8;
            }
            if(!e->packed){
                if(e->size>space)return large;
                memcpy(out+pos,p,e->size);e->packed=e->size;
            }
            space-=e->packed;pos+=e->packed;
        }
        e->end=pos;
        write_record(out+e->local,e,false);
    }
    u32 start=pos;
    for(int i=0;i<z->count;i++){
        ZipEntry *e=z->entries+i;
        write_record(out+pos,e,true);
        pos+=46+strlen(e->path)+e->folder;
    }
    u8 *end=out+pos;
    memset(end,0,22);
    put32(end,END);put16(end+8,z->count);put16(end+10,z->count);
    put32(end+12,pos-start);put32(end+16,start);
    z->bytes=pos+22;return NULL;
}
