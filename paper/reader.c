#include "inside.h"
/* Newest xref entries take precedence over previous incremental revisions,
 * including objects freed in a later revision. Compressed object streams
 * are expanded once into the high end of the private document arena. */
enum { FREE_ENTRY=3, PLACED=1, PACKED_OBJECT=2 };
static void fail(Book *b,int reason){if(!b->error)b->error=reason;}
static int read_int(Book *b,Scan *s){return number(pdf_read(b,s,false),-1);}
static Token indirect(Book *b,u32 off,int id,int generation){
    if(off>=b->length)return (Token){0};
    Scan s={b->input+off,b->input+b->length};
    int n=read_int(b,&s),g=read_int(b,&s);
    if(n<=0||n>=OBJ_MAX||g<0||g>65535||(id&&(n!=id||generation!=g))||!op(pdf_read(b,&s,false),"obj"))return (Token){0};
    return pdf_read(b,&s,true);
}
static Token object(Book *b,int id);
static bool unpack(Book *b,int group){
    if(group<=0||group>=OBJ_MAX)return false;
    Entry *info=b->entries+group;
    if(info->type!=PLACED||info->state==2)return false;
    Token dir=object(b,group);
    if(!name(pdf_get(b,dir,"Type"),"ObjStm"))return false;
    info->state=2;
    int count=pdf_integer(b,dir,"N",-1),start=pdf_integer(b,dir,"First",-1);
    if(count<1||count>=OBJ_MAX||start<1)return false;
    u32 mark=b->used;
    StreamData d=pdf_decode(b,dir);
    if(!d.p||d.jpeg||d.n<=(u32)start||b->error)return false;
    u32 size=align_up(d.n,16);
    if(size>b->permanent-mark){fail(b,PAPER_MEMORY);return false;}
    b->permanent-=size;
    u8 *base=(u8*)b+b->permanent;
    memmove(base,d.p,d.n);
    b->used=mark;
    Scan index={base,base+start};
    int last=-1;
    for(int i=0;i<count;i++){
        int n=read_int(b,&index),off=read_int(b,&index);
        if(n<1||n>=OBJ_MAX||off<=last||(u32)off>=d.n-start)return false;
        last=off;
        Entry *e=b->entries+n;
        if(e->type!=PACKED_OBJECT||e->pos!=(u32)group||e->slot!=i)continue;
        Scan s={base+start+off,base+d.n};
        b->objects[n]=pdf_read(b,&s,true);
        if(!b->objects[n].kind)return false;
        e->state=1;
    }
    return true;
}
static Token object(Book *b,int id){
    Token none={0};
    if(id<1||id>=OBJ_MAX||!spend(b,3))return none;
    Entry *e=b->entries+id;
    if(e->state)return b->objects[id];
    if(b->depth>=PDF_DEPTH){fail(b,PAPER_LIMIT);return none;}
    b->depth++;
    if(e->type==PLACED){
        b->objects[id]=indirect(b,e->pos,id,e->slot);
        e->state=1;
    }else if(e->type==PACKED_OBJECT&&!unpack(b,e->pos))fail(b,PAPER_FORMAT);
    b->depth--;
    return b->objects[id];
}
Token pdf_resolve(Book *b,Token v){
    for(int i=0;v.kind==PDF_REF;i++){
        if(i>=12){fail(b,PAPER_LIMIT);return (Token){0};}
        Scan s=view(v);
        int id=read_int(b,&s),gen=read_int(b,&s);
        if(id<1||id>=OBJ_MAX)return (Token){0};
        Entry e=b->entries[id];
        if(gen!=(e.type==PACKED_OBJECT?0:e.slot))return (Token){0};
        v=object(b,id);
    }
    return v;
}
static void remember(Book *b,int i,u32 type,u32 off,u32 slot){
    if(i<=0||i>=OBJ_MAX||b->entries[i].type)return;
    if((type!=PLACED&&type!=PACKED_OBJECT)||slot>65535||
       (type==PACKED_OBJECT&&(off>=OBJ_MAX||off==0))||(type==PLACED&&off>=b->length))type=FREE_ENTRY;
    b->entries[i]=(Entry){off,slot,type,0};
}
static Token classic(Book *b,Scan *s){
    while(!b->error){
        Token t=pdf_read(b,s,false);
        if(op(t,"trailer"))return pdf_read(b,s,true);
        int start=number(t,-1),count=read_int(b,s);
        if(start<0||count<0||count>OBJ_MAX-start)break;
        for(int i=0;i<count;i++){
            int off=read_int(b,s),generation=read_int(b,s);
            Token state=pdf_read(b,s,false);
            if(off<0||generation<0||(!op(state,"f")&&!op(state,"n")))return (Token){0};
            remember(b,start+i,op(state,"n")?PLACED:FREE_ENTRY,off,generation);
        }
    }
    return (Token){0};
}
static bool xref_stream(Book *b,Token dict){
    if(!name(pdf_find(b,dict,"Type"),"XRef"))return false;
    int size=number(pdf_find(b,dict,"Size"),0);
    if(size<=0||size>OBJ_MAX)return false;
    Scan widths=members(pdf_find(b,dict,"W"));
    int w[3],stride=0;
    for(int i=0;i<3;i++){
        w[i]=read_int(b,&widths);
        if(w[i]<0||w[i]>8)return false;
        stride+=w[i];
    }
    if(!stride)return false;
    u32 mark=b->used;
    StreamData data=pdf_decode(b,dict);
    if(!data.p||data.jpeg)return false;
    Token index=pdf_find(b,dict,"Index");
    Scan list=members(index);
    u32 at=0;
    do{
        int first=index.kind?read_int(b,&list):0;
        int count=index.kind?read_int(b,&list):size;
        if(first<0||count<1||count>OBJ_MAX-first||(u32)count>(data.n-at)/stride)return false;
        for(int j=0;j<count;j++){
            u64 field[3]={!w[0],0,0};
            for(int i=0;i<3;i++){
                for(int k=0;k<w[i];k++)field[i]=field[i]*256+data.p[at++];
                if(field[i]>0xffffffffu)return false;
            }
            remember(b,first+j,field[0],field[1],field[2]);
        }
        pdf_skip(&list);
    }while(list.p!=list.end);
    b->used=mark;return true;
}
static bool load_xrefs(Book *b){
    if(b->length<20)return false;
    int at=b->length-9,limit=max(0,at-4096);
    for(;at>=limit;at--)if(!memcmp(b->input+at,"startxref",9))break;
    if(at<limit)return false;
    Scan tail={b->input+at+9,b->input+b->length};
    int off=read_int(b,&tail);
    int visited[XREF_CHAIN],count=0;
    while(off>0&&(u32)off<b->length&&!b->error){
        if(count>=XREF_CHAIN){fail(b,PAPER_LIMIT);return false;}
        for(int i=0;i<count;i++)if(visited[i]==off)return false;
        visited[count++]=off;
        Scan s={b->input+off,b->input+b->length};
        Token trailer;
        if(op(pdf_read(b,&s,false),"xref"))trailer=classic(b,&s);
        else{
            trailer=indirect(b,off,0,0);
            if(!xref_stream(b,trailer))return false;
        }
        if(trailer.kind!=PDF_DICT)return false;
        Token enc=pdf_find(b,trailer,"Encrypt");
        if(enc.kind&&!op(enc,"null")){fail(b,PAPER_LOCKED);return false;}
        if(!b->root.kind)b->root=pdf_find(b,trailer,"Root");
        int hybrid=number(pdf_find(b,trailer,"XRefStm"),0);
        if(hybrid>0&&!xref_stream(b,indirect(b,hybrid,0,0)))return false;
        off=number(pdf_find(b,trailer,"Prev"),0);
        if(!off)return b->root.kind==PDF_REF;
    }
    return false;
}
static bool tree(Book *b,Token ref,Token res,Token box,Token crop,int angle,int depth){
    if(depth>PDF_DEPTH||b->pages==PAPER_PAGES){fail(b,PAPER_LIMIT);return false;}
    int id=pdf_ref_id(ref);
    if(id<=0||id>=OBJ_MAX)return false;
    u8 *slot=b->page_seen+id/8,flag=1u<<(id&7);
    if(*slot&flag)return false;
    *slot|=flag;
    Token node=pdf_resolve(b,ref);
    if(node.kind!=PDF_DICT)return false;
    Token own=pdf_get(b,node,"Resources");if(own.kind==PDF_DICT)res=own;
    own=pdf_get(b,node,"MediaBox");if(own.kind==PDF_ARRAY)box=own;
    own=pdf_get(b,node,"CropBox");if(own.kind==PDF_ARRAY)crop=own;
    angle=pdf_integer(b,node,"Rotate",angle)%360;
    if(angle<0)angle+=360;
    Token type=pdf_get(b,node,"Type");
    if(name(type,"Pages")){
        Token kids=pdf_get(b,node,"Kids");if(kids.kind!=PDF_ARRAY)return false;
        Scan list=members(kids);pdf_skip(&list);
        while(list.p!=list.end){
            Token child=pdf_read(b,&list,true);
            if(!tree(b,child,res,box,crop,angle,depth+1))return false;
            pdf_skip(&list);
        }
        return !b->error;
    }
    if(!name(type,"Page"))return false;
    double m[4]={0,0,612,792};
    if(!pdf_numbers(b,crop,m,4)&&!pdf_numbers(b,box,m,4))return false;
    double w=m[2]-m[0],h=m[3]-m[1];
    if(w<1||h<1||w>40000||h>40000||angle%90)return false;
    b->page[b->pages++]=(Leaf){node,res,m[0],m[1],m[2],m[3],angle};
    return !b->error;
}
int paper_open(Book **out,const void *file,u32 size,void *arena,u32 capacity){
    if(!out)return PAPER_FORMAT;
    *out=NULL;
    if(size>PAPER_BYTES)return PAPER_LIMIT;
    if(!arena||capacity<sizeof(Book)||capacity>128u<<20||((uintptr_t)arena&15))return PAPER_MEMORY;
    if(!paper_header(file,size))return PAPER_FORMAT;
    Book *b=arena;
    memset(b,0,sizeof *b);
    b->input=file;b->length=size;b->permanent=capacity&~15u;
    b->used=align_up(sizeof *b,16);b->gas=128u<<20;
    if(b->permanent<b->used)return PAPER_MEMORY;
    b->entries=zeroed(b,OBJ_MAX*sizeof(Entry));
    b->objects=zeroed(b,OBJ_MAX*sizeof(Token));
    b->page=zeroed(b,PAPER_PAGES*sizeof(Leaf));
    if(b->error)return b->error;
    if(!load_xrefs(b))return b->error?b->error:PAPER_FORMAT;
    Token catalog=pdf_resolve(b,b->root),pages=pdf_find(b,catalog,"Pages");
    if(!tree(b,pages,(Token){0},(Token){0},(Token){0},0,0)||!b->pages)
        return b->error?b->error:PAPER_FORMAT;
    b->base=b->used;*out=b;return PAPER_OK;
}
int paper_count(const Book *b){return b?b->pages:0;}
bool paper_size(const Book *b,int n,int *width,int *height){
    if(!b||!width||!height||n<0||n>=b->pages)return false;
    Leaf l=b->page[n];
    int w=l.x1-l.x0+.5,h=l.y1-l.y0+.5;
    *width=l.angle%180?h:w;
    *height=l.angle%180?w:h;
    return true;
}
