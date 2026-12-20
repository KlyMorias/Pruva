#include "inside.h"
#include "inflate.h"
/* Filters produce contiguous output in the page arena. Scratch space is
 * reclaimed by the enclosing page, image or object-stream operation. */
static int ascii_hex(const u8 *src,u32 n,u8 *dst,u32 cap){
    u32 count=0;int hi=-1;
    for(u32 i=0;i<n;i++){
        int v=src[i];
        if(v=='>')break;
        if(ws(v))continue;
        if((v=nibble(v))<0||count>=cap)return -1;
        if(hi<0)hi=v;
        else{dst[count++]=hi*16+v;hi=-1;}
    }
    if(hi>=0)dst[count++]=hi*16;
    return count;
}
static int ascii85(const u8 *src,u32 n,u8 *dst,u32 cap){
    u64 v=0;u32 group=0,count=0;
    for(u32 i=0;i<=n;i++){
        int c=i==n?'~':src[i];
        if(ws(c))continue;
        if(c=='z'){
            if(group||cap-count<4)return -1;
            memset(dst+count,0,4);count+=4;continue;
        }
        if(c=='~'){
            if(group==1)return -1;
            if(!group)break;
            for(u32 j=group;j<5;j++)v=85*v+84;
        }else{
            if(c<'!'||c>'u')return -1;
            v=85*v+c-'!';
            if(++group<5)continue;
        }
        if(v>0xffffffffu||cap-count<group-1)return -1;
        for(u32 j=0;j+1<group;j++)dst[count++]=v>>(24-8*j);
        if(c=='~')break;
        v=group=0;
    }
    return count;
}
static int run_length(const u8 *s,u32 n,u8 *out,u32 cap){
    u32 count=0;
    for(u32 i=0;i<n;){
        u32 c=s[i++];
        if(c==128)return count;
        u32 size=c<128?c+1:257-c;
        if(size>cap-count||i==n)return -1;
        if(c<128){
            if(size>n-i)return -1;
            memcpy(out+count,s+i,size);i+=size;
        }else memset(out+count,s[i++],size);
        count+=size;
    }
    return -1;
}
static int predict(Book *b,Token parms,u8 *data,u32 len){
    int method=pdf_integer(b,parms,"Predictor",1);
    if(method==1)return len;
    int colors=pdf_integer(b,parms,"Colors",1);
    int bits=pdf_integer(b,parms,"BitsPerComponent",8);
    int width=pdf_integer(b,parms,"Columns",1);
    if(width<1||width>65536||colors<1||colors>8||bits<1||bits>16)return -1;
    u32 stride=(colors*width*bits+7)/8,bpp=(colors*bits+7)/8;
    if(method==2&&bits==8){
        if(len%stride)return -1;
        for(u32 row=0;row<len;row+=stride)
            for(u32 j=bpp;j<stride;j++)data[row+j]+=data[row+j-bpp];
        return len;
    }
    if(method<10||method>15||len%(stride+1))return -1;
    u8 *src=data,*out=data;
    while(src<data+len){
        int filter=*src++;
        if(filter>4)return -1;
        for(u32 i=0;i<stride;i++){
            int a=i>=bpp?*(out-bpp):0;
            int v=out>=data+stride?*(out-stride):0;
            int c=i>=bpp&&out>=data+stride?*(out-stride-bpp):0;
            int value=*src++;
            if(filter==1)value+=a;
            if(filter==2)value+=v;
            if(filter==3)value+=(a+v)/2;
            if(filter==4){
                int p=a+v-c,pa=abs_i(p-a),pb=abs_i(p-v),pc=abs_i(p-c);
                value+=pa<=pb&&pa<=pc?a:pb<=pc?v:c;
            }
            *out++=value;
        }
    }
    return out-data;
}
static StreamData decode(Book *b,Token dict){
    StreamData none={0};
    if(dict.kind!=PDF_DICT)return none;
    int n=pdf_integer(b,dict,"Length",-1);
    if(n<0||(u32)n>b->length)return none;
    const u8 *pos=dict.p+dict.n;
    if((uintptr_t)pos<(uintptr_t)b->input||(uintptr_t)pos>(uintptr_t)b->input+b->length)return none;
    Scan r={pos,b->input+b->length};
    pdf_skip(&r);
    if(r.end-r.p<7||memcmp(r.p,"stream",6))return none;
    r.p+=6;
    while(r.p!=r.end&&(*r.p==' '||*r.p=='\t'))r.p++;
    if(r.p==r.end||(*r.p!='\r'&&*r.p!='\n'))return none;
    if(*r.p++=='\r'&&r.p!=r.end&&*r.p=='\n')r.p++;
    if(n>r.end-r.p)return none;
    StreamData d={r.p,n,false};
    r.p+=n;pdf_skip(&r);
    if(r.end-r.p<9||memcmp(r.p,"endstream",9))return none;
    Token filters=pdf_get(b,dict,"Filter"),parms=pdf_get(b,dict,"DecodeParms");
    if(!filters.kind||op(filters,"null"))return d;
    Scan fs=members(filters),ps=members(parms);
    for(int i=0;i<6&&!b->error;i++){
        Token filter=filters.kind==PDF_ARRAY?pdf_resolve(b,pdf_read(b,&fs,true)):(i?(Token){0}:filters);
        Token args=parms.kind==PDF_ARRAY?pdf_resolve(b,pdf_read(b,&ps,true)):(i?(Token){0}:parms);
        if(!filter.kind)return d;
        if(d.jpeg||!spend(b,d.n/8+40))return none;
        if(name(filter,"DCTDecode")||name(filter,"DCT")){d.jpeg=true;continue;}
        u32 room=min(EXPANDED,left(b));u8 *dst=(u8*)b+b->used;
        int out=-1;
        if(name(filter,"FlateDecode")||name(filter,"Fl")){
            u32 written;
            if(!zlib_unpack(d.p,d.n,dst,room,&written))return none;
            if(!space(b,written))return none;
            out=predict(b,args,dst,written);
        }else{
            if(name(filter,"ASCII85Decode")||name(filter,"A85"))out=ascii85(d.p,d.n,dst,room);
            if(name(filter,"ASCIIHexDecode")||name(filter,"AHx"))out=ascii_hex(d.p,d.n,dst,room);
            if(name(filter,"RunLengthDecode")||name(filter,"RL"))out=run_length(d.p,d.n,dst,room);
            if(out>=0&&!space(b,out))return none;
        }
        if(out<0||!spend(b,out/4+16))return none;
        d=(StreamData){dst,out,false};
    }
    return none;
}
StreamData pdf_decode(Book *b,Token dict){
    if(b->depth>=PDF_DEPTH){b->error=PAPER_LIMIT;return (StreamData){0};}
    b->depth++;
    StreamData d=decode(b,dict);
    b->depth--;return d;
}
