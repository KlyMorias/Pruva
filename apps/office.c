#include "apps.h"
#include "office_job.h"
#include "worker.h"

_Static_assert(sizeof(OfficeResult)<=sizeof(PvaSurface),"worker output capacity");
/* Create a real, interoperable empty file in the chosen directory. Leave
 * the current editor alone if it cannot save or we run out of space. */
void office_create(int parent,bool grid){
    if(!(grid?sheet_flush():writer_flush()))return;
    const int limit=65536;
    u8 *out=page_acquire(limit);
    u32 bytes=0;
    if(out&&grid){
        Sheet *s=page_acquire(sizeof *s);
        CalcTable *c=page_acquire(sizeof *c);
        if(s&&c){
            sheet_reset(s,',');sheet_calculate(c,s);
            bytes=office_workbook(c,OFFICE_XLSX,out,limit);
        }
        page_release(s);page_release(c);
    }else if(out){
        RichText *d=page_acquire(sizeof *d);
        if(d){
            memset(d,0,sizeof *d);
            bytes=office_document(d,OFFICE_DOCX,out,limit);
            page_release(d);
        }
    }
    int id=-1;
    if(bytes)id=grid?fs_unique(parent,NODE_BOOK,"Yeni tablo",".xlsx"):
                fs_unique(parent,NODE_WORD,"Yeni belge",".docx");
    bool ok=id>=0&&fs_write(id,out,bytes);
    page_release(out);
    if(!ok){
        if(id>=0){fs_trash(id);fs_remove(id);}
        toast(S_WARNING,"Dosya oluşturulamadı. Klasörü ve boş alanı kontrol et.");
        return;
    }
    node(id)->tag=grid?OWN_SHEET:OWN_WORD;
    launch(grid?APP_SHEET:APP_WRITER,id);
}
int office_kind(int id){
    const Node *n=node(id);
    if(!n||fs_child(FS_TRASH,id))return 0;
    if(n->type==NODE_WORD)return name_suffix(n->name,".odt")?OFFICE_ODT:OFFICE_DOCX;
    if(n->type==NODE_BOOK)return name_suffix(n->name,".ods")?OFFICE_ODS:OFFICE_XLSX;
    return 0;
}
const char *office_error(int code){
    switch(code){
        case OFFICE_NO_MEMORY:return "Belge için yeterli boş bellek yok.";
        case OFFICE_LIMIT:return "Belge, tablo veya hücre boyutu sınırı aşıldı.";
        case OFFICE_UNSUPPORTED:return "Bu dosya türü henüz desteklenmiyor.";
        case OFFICE_ERROR:return "Belge açılamadı. Kaynak değişti veya işlem durduruldu.";
        default:return "Belge bozuk, şifreli veya desteklenmeyen bir biçimde.";
    }
}
const char *office_warning(int flags){
    if(flags&OFFICE_OUTSIDE)return "Sınırı aşan hücreler veya sayfalar atlandı.";
    if(flags&OFFICE_FORMULAS)return "Bazı formüller için kayıtlı değerler kullanıldı.";
    if(flags&(OFFICE_PICTURES|OFFICE_OBJECTS))return "Resimler ve gömülü nesneler gösterilmiyor.";
    if(flags&OFFICE_TABLES)return "Tablolar düz metne çevrildi.";
    if(flags&OFFICE_FIELDS)return "Bağlantı veya alanların yalnızca metni gösteriliyor.";
    if(flags&OFFICE_STYLES)return "Bazı biçimler sadeleştirildi.";
    return "Özgün dosya korunuyor.";
}
void office_close(OfficeJob *j){
    task_stop(&j->task);*j=(OfficeJob){0};dirty=true;
}
static void fail(OfficeJob *j,int reason){
    office_close(j);j->error=reason;j->phase=JOB_FAILED;
    logf_("Office: failed reason=%d\n",reason);
}
void office_start(OfficeJob *j,int source,int index){
    office_close(j);
    int format=office_kind(source);
    if(!format){fail(j,OFFICE_ERROR);return;}
    const Node *n=node(source);
    if(!n->len||n->len>OFFICE_BYTES){fail(j,OFFICE_LIMIT);return;}
    size_t bytes;
    const u8 *code=application_package(A_OFFICE,&bytes);
    if(!code||!task_worker_start(&j->task,code,bytes)){fail(j,OFFICE_NO_MEMORY);return;}
    j->request=(OfficeRequest){.format=format,.size=n->len,.index=max(0,index)};
    for(int extra=OFFICE_SCRATCH;extra>=2<<20;extra-=4<<20){
        j->request.capacity=align_up(n->len,4096)+extra;
        j->memory=task_worker_memory(&j->task,j->request.capacity);
        if(j->memory)break;
    }
    if(!j->memory){fail(j,OFFICE_NO_MEMORY);return;}
    j->phase=JOB_LOADING;j->source=source;j->focus=index;
    j->revision=file_revision[source];
    logf_("Office: open id=%d format=%d sheet=%d bytes=%u\n",source,format,index,n->len);
}
static bool bounded(const char *s,int limit){
    int n=0;while(n<limit&&s[n])n++;
    if(n>=limit)return false;
    const char *p=s;
    while(*p){u32 c=utf8_next(&p);if(c==0xfffd||(c<32&&c!=9&&c!=10)||c==127)return false;}
    return true;
}
static bool valid_table(const OfficeResult *o,int index){
    if(o->count<1||o->count>OFFICE_SHEETS||o->selected!=index||index<0||index>=o->count)return false;
    for(int k=0;k<o->count;k++)if(!bounded(o->names[k],OFFICE_NAME))return false;
    const Sheet *s=&o->grid;
    if(s->delimiter!=','||s->rows<0||s->cols<0||s->rows>SHEET_ROWS||s->cols>SHEET_COLS||
       s->text[0]||s->used<1||s->used>SHEET_TEXT)return false;
    for(int y=0;y<SHEET_ROWS;y++){
        if(s->widths[y]>s->cols||(y>=s->rows&&s->widths[y]))return false;
        for(int x=0;x<SHEET_COLS;x++){
            u32 at=s->index[y][x];
            if(at&&((int)x>=s->widths[y]||at>=(u32)s->used||!bounded(s->text+at,min(CELL_LIMIT,s->used-at))))return false;
        }
    }
    return true;
}
void office_poll(OfficeJob *j){
    if(!j->phase||j->phase==JOB_FAILED)return;
    if(!office_kind(j->source)||file_revision[j->source]!=j->revision){fail(j,OFFICE_ERROR);return;}
    if(j->phase==JOB_LOADING){
        int n=min(3*FS_CHUNK,j->request.size-j->loaded);
        if(!fs_read_at(j->source,j->loaded,j->memory+j->loaded,n)){fail(j,OFFICE_ERROR);return;}
        j->loaded+=n;dirty=true;
        if(j->loaded!=j->request.size)return;
        *(OfficeRequest*)(j->task.space+PVA_INPUT)=j->request;
        j->phase=JOB_PARSING;
    }
    if(j->phase!=JOB_PARSING)return;
    int status=task_worker_poll(&j->task,4);
    if(!status)return;
    if(status<0){fail(j,OFFICE_ERROR);return;}
    /* Read the reply only after the worker yielded. Treat all lengths,
     * offsets, styles and strings as untrusted before touching the GUI. */
    const OfficeResult *o=(const OfficeResult*)(j->task.space+PVA_OUTPUT);
    if(o->status){fail(j,o->status);return;}
    bool grid=j->request.format==OFFICE_XLSX||j->request.format==OFFICE_ODS;
    if(grid?!valid_table(o,j->request.index):!rich_valid(&o->rich)){fail(j,OFFICE_INVALID);return;}
    j->result=o;
    j->phase=grid&&j->focus<0&&o->count>1?JOB_CHOOSE:JOB_READY;
    j->focus=o->selected;
    dirty=true;
    logf_("Office: imported id=%d sheets=%d flags=%d CPL=%u\n",j->source,o->count,o->flags,(u32)(j->task.regs.cs&3));
}
