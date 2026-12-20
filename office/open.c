#include "inside.h"

void *allocate_part(Reader *r,u32 bytes){
    size_t n=align_up(bytes,8);
    if(n>r->free)return NULL;
    u8 *p=r->arena;
    r->arena+=n;r->free-=n;
    return memset(p,0,n);
}
int open_part(Reader *r,const char *name,bool optional){
    for(int i=0;i<r->zip.count;i++){
        ZipEntry *e=r->zip.entries+i;
        if(e->folder||strcmp(e->path,name))continue;
        if(!e->size||e->size>r->capacity||!zip_unpack(&r->zip,i,r->file,r->size,r->part,r->capacity))
            return OFFICE_INVALID;
        xml_begin(&r->xml,(const char*)r->part,e->size);
        return r->xml.kind==X_BAD?OFFICE_INVALID:OFFICE_OK;
    }
    return optional?OFFICE_UNSUPPORTED:OFFICE_INVALID;
}
int office_open(const u8 *data,u32 size,int format,int index,OfficeResult *out,void *scratch,u32 bytes){
    if(!data||!size||!out||!scratch||size>OFFICE_BYTES||index<0||index>=OFFICE_SHEETS)return OFFICE_LIMIT;
    if(bytes<sizeof(Reader)||(uintptr_t)scratch%8)return OFFICE_NO_MEMORY;
    memset(out,0,sizeof *out);
    Reader *r=scratch;
    memset(r,0,sizeof *r);
    r->output=out;r->file=data;r->size=size;
    if(zip_index(&r->zip,data,size))return OFFICE_INVALID;
    u32 largest=0;
    for(int i=0;i<r->zip.count;i++){
        ZipEntry *e=r->zip.entries+i;
        if(name_suffix(e->path,".xml")||name_suffix(e->path,".rels"))largest=max(largest,e->size);
        if(name_suffix(e->path,".bin")||name_suffix(e->path,".vba"))out->flags|=OFFICE_OBJECTS;
    }
    if(!largest)return OFFICE_INVALID;
    largest=align_up(largest,8);
    if(largest>bytes-sizeof *r)return OFFICE_NO_MEMORY;
    r->part=(u8*)(r+1);r->capacity=largest;
    r->arena=r->part+largest;r->free=bytes-sizeof *r-largest;
    if(format==OFFICE_DOCX||format==OFFICE_ODT)return office_word(r,format==OFFICE_ODT);
    if(format==OFFICE_XLSX||format==OFFICE_ODS)return office_book(r,format==OFFICE_ODS,index);
    return OFFICE_UNSUPPORTED;
}
