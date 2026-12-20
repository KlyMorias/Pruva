/* Small RFC 1951 writer. A single fixed-code block and a bounded hash
 * chain make compression predictable. The ZIP writer falls back to
 * STORED whenever that needs fewer bytes or scratch RAM is unavailable.
 */
#include "inflate.h"
enum { WINDOW=32768, MASK=WINDOW-1 };
typedef struct { u32 head[WINDOW],prev[WINDOW]; } Dictionary;
typedef struct {u8 *p,*end;u32 bits,n;bool full;} Output;
static void emit(Output *w,u32 value,int bits){
    w->bits|=value<<w->n;w->n+=bits;
    while(w->n>=8){
        if(w->p==w->end)w->full=true;
        else *w->p++=w->bits&255;
        w->bits>>=8;w->n-=8;
    }
}
static void code(Output *w,u32 value,int count){
    u32 reverse=0;
    for(int i=0;i<count;i++){reverse=reverse*2+(value&1);value>>=1;}
    emit(w,reverse,count);
}
static void symbol(Output *w,int value){
    if(value<144)code(w,48+value,8);
    else if(value<256)code(w,400+value-144,9);
    else if(value<280)code(w,value-256,7);
    else code(w,192+value-280,8);
}
static void reference(Output *w,int length,int distance){
    static const u16 base[29]={3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
    int slot=0;
    while(slot<28&&length>=base[slot+1])slot++;
    symbol(w,257+slot);
    if(slot>=8&&slot!=28)emit(w,length-base[slot],slot/4-1);
    if(distance<=4)code(w,distance-1,5);
    else{
        unsigned v=distance-1;
        int extra=30-__builtin_clz(v);
        code(w,(extra+1)*2+((v>>extra)&1),5);
        emit(w,v&((1u<<extra)-1),extra);
    }
}
static inline u32 hash(const u8 *p){
    u32 x=p[0]|(p[1]<<8)|(p[2]<<16);
    return (x*0x9e3779b1u)>>(32-15);
}
u32 deflate_raw(const u8 *data,u32 n,u8 *dest,u32 capacity){
    if(!data||!dest||!capacity||n>0x7fffffffu)return 0;
    Dictionary *dict=n>=3?page_acquire(sizeof *dict):NULL;
    if(n>=3&&!dict)return 0;
    Output w={.p=dest,.end=dest+capacity};
    emit(&w,3,3); /* BFINAL=1, BTYPE=01 */
    u64 budget=16ull*n+4096;
    for(u32 pos=0;pos<n&&!w.full;){
        int best=2,distance=0;
        if(n-pos>=3&&budget){
            int limit=min(258,n-pos);
            u32 token=dict->head[hash(data+pos)];
            for(int t=0;token&&t<24&&budget;t++){
                u32 prior=token-1;
                if(prior>=pos||pos-prior>WINDOW)break;
                token=dict->prev[prior&MASK];
                --budget;
                if(data[prior+best]!=data[pos+best])continue;
                int l=0;
                while(l<limit&&data[prior+l]==data[pos+l])l++;
                budget=budget>(u32)l?budget-l:0;
                if(l>best){
                    best=l;distance=pos-prior;
                    if(best==limit)break;
                }
            }
        }
        if(best>=3&&(best>3||distance<=4096))reference(&w,best,distance);
        else{symbol(&w,data[pos]);best=1;}
        for(int i=0;i<best;i++,pos++)if(n-pos>=3){
            int h=hash(data+pos);
            dict->prev[pos&MASK]=dict->head[h];dict->head[h]=pos+1;
        }
    }
    symbol(&w,256);
    if(w.n)emit(&w,0,8-w.n);
    if(dict)page_release(dict);
    return w.full?0:(u32)(w.p-dest);
}
u32 zlib_pack(const u8 *src,u32 bytes,u8 *out,u32 capacity){
    if(!src||!out||capacity<8)return 0;
    u32 n=deflate_raw(src,bytes,out+2,capacity-6);
    if(!n)return 0;
    out[0]=0x78;out[1]=1;
    u32 a=1,b=0;
    for(u32 i=0;i<bytes;i++){
        a+=src[i];if(a>=65521)a-=65521;
        b+=a;if(b>=65521)b-=65521;
    }
    out[n+2]=b>>8;out[n+3]=b;
    out[n+4]=a>>8;out[n+5]=a;
    return n+6;
}
