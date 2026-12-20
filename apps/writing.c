/* Yazı document ownership, grouped editing history and transactional
 * saves. External Word/OpenDocument files always open as detached drafts. */
#include "write.h"
#include "publish.h"
#include "picker.h"

Manuscript prose={.file=-1,.original=-1};
static void forget(int first){
    for(int i=first;i<prose.count;i++){
        page_release(prose.history[i]);prose.history[i]=NULL;
    }
    prose.count=first;
}
static void invalidate(void){
    prose.pending=prose.reflow=prose.track=dirty=true;
    prose.save_at=now+1850;
}
static void revision(Draft *new){
    forget(prose.index+1);
    if(prose.count==WRITE_HISTORY){
        page_release(prose.history[0]);
        memmove(prose.history,prose.history+1,(--prose.count)*sizeof(Draft*));
    }
    prose.current=prose.history[prose.count]=new;prose.index=prose.count++;
    prose.group=false;invalidate();
}
static Draft *copy_draft(void){
    Draft *tmp=page_acquire(sizeof *tmp);
    if(!tmp){toast(S_WARNING,"Düzenleme için yeterli bellek yok.");return NULL;}
    *tmp=*draft();return tmp;
}
void write_position(int caret,bool extend){
    Draft *d=draft();RichText *doc=article();
    d->caret=clamp(caret,0,doc->length);
    if(!extend)d->anchor=d->caret;
    int pos=begin_selection();
    if(d->anchor==d->caret&&pos&&doc->text[pos-1]!='\n')pos--;
    d->style=doc->run[pos];
    prose.group=false;prose.track=dirty=true;
}
void write_edit(const char *s,bool merge,bool page){
    int a=begin_selection(),b=end_selection(),n=strlen(s);
    if(!n&&a==b)return;
    if(n>=RICH_CAP-article()->length+(b-a)){toast(S_WARNING,"Belge 96 KiB metin sınırına ulaştı.");return;}
    bool extend=merge&&prose.group&&a==b&&now-prose.typed<=760;
    Draft *tmp=extend?draft():copy_draft();
    if(!tmp)return;
    RichText *d=&tmp->content;
    int mode=d->para[a],style=tmp->style;
    if(!rich_insert(d,a,b,s,n,style,mode)){
        if(!extend)page_release(tmp);
        toast(S_WARNING,"Metin eklenemedi. Karakterleri ve boyutu kontrol et.");return;
    }
    tmp->caret=tmp->anchor=a+n;
    if(page)rich_paragraph(d,tmp->caret,tmp->caret,P_BREAK,P_BREAK);
    if(n&&s[n-1]=='\n'){
        tmp->style=0;if(tmp->caret==d->length)d->run[tmp->caret]=0;
    }
    if(extend)invalidate();else revision(tmp);
    prose.group=merge;prose.typed=now;
}
void write_format(int mask,int value){
    int a=begin_selection(),b=end_selection();
    if(value<0)value=draft()->style^mask;
    int new=(draft()->style&~mask)|(value&mask);
    if(a==b){
        draft()->style=new;prose.group=false;dirty=true;
    }else{
        Draft *tmp=copy_draft();if(!tmp)return;
        rich_style(&tmp->content,a,b,mask,new);
        tmp->style=new;revision(tmp);
    }
}
void write_align(int mask,int value){
    Draft *tmp=copy_draft();if(!tmp)return;
    rich_paragraph(&tmp->content,begin_selection(),end_selection(),mask,value);
    revision(tmp);
}
void write_copy(bool cut){
    int a=begin_selection(),b=end_selection(),n=b-a;
    if(!n)return;
    if(n>=(int)sizeof clipboard){toast(S_WARNING,"Pano 32 KiB’tan küçük seçimleri alır.");return;}
    memcpy(clipboard,article()->text+a,n);clipboard[n]=0;
    for(int i=0;i<n;i++)if(clipboard[i]=='\v')clipboard[i]='\n';
    clipboard_record();
    if(cut)write_edit("",false,false);
    else toast(S_COPY,"Seçim düz metin olarak kopyalandı.");
}
static void undo(bool redo){
    int index=prose.index+(redo?1:-1);
    if(index<0||index>=prose.count)return;
    prose.current=prose.history[prose.index=index];prose.group=false;invalidate();
}
bool write_attached(void){
    int id=prose.file;
    return id>=FS_FIRST&&office_kind(id)==prose.format&&
        file_revision[id]==prose.revision&&node(id)->tag==OWN_WORD;
}
static const char *encode(int id){
    int format=office_kind(id);
    if(format!=OFFICE_DOCX&&format!=OFFICE_ODT)return "Dosya türü desteklenmiyor.";
    u8 *out=page_acquire(OFFICE_BYTES);
    if(!out)return "Kaydetmek için yeterli bellek yok.";
    u32 n=office_document(article(),format,out,OFFICE_BYTES);
    bool ok=n&&fs_write(id,out,n);
    page_release(out);
    if(!n)return "Biçimlendirme sınırı aşıldı veya bellek yetersiz.";
    if(!ok)return "Dosya yazılamadı. Boş alanı kontrol et.";
    node(id)->tag=OWN_WORD;prose.file=id;
    prose.revision=file_revision[id];prose.format=format;prose.original=-1;
    COPY(prose.title,node(id)->name);
    prose.flags=0;prose.pending=prose.group=false;dirty=true;
    logf_("Writer: saved id=%d format=%d length=%d bytes=%u\n",id,format,article()->length,n);
    return NULL;
}
static const char *store(int parent,const char *name){
    int id=fs_create(parent,NODE_WORD,name);
    if(id<0)return "Bu ad kullanılıyor veya klasör dolu.";
    const char *error=encode(id);
    if(error){fs_trash(id);fs_remove(id);}
    return error;
}
static void sync_disk(void){
    if(!volume)toast(S_INFO,"Belge geçici bellekte.");
    else if(fs_save())toast(S_CHECK,"Belge diske kaydedildi.");
    else toast(S_WARNING,"Belge bellekte kaldı. Disk kaydı başarısız.");
}
static const char *save_copy(int source,int folder,const char *s){
    (void)source;
    char name[FS_NAME];
    COPY(name,s);
    if(!name_suffix(s,".docx")&&!name_suffix(s,".odt")){
        if(strchr(s,'.')||strlen(s)>FS_NAME-6)return "DOCX veya ODT uzantısı kullan.";
        CAT(name,".docx");
    }
    const char *error=store(folder,name);
    if(!error)sync_disk();
    return error;
}
static int parent(void){
    if(write_attached())return node(prose.file)->parent;
    int id=prose.original;
    if(id>=FS_FIRST&&office_kind(id)&&file_revision[id]==prose.source_revision)return node(id)->parent;
    return FS_DOCS;
}
static bool spare(int folder,char *s){
    const char *name=write_attached()?node(prose.file)->name:prose.title;
    if(!*name||(!name_suffix(name,".docx")&&!name_suffix(name,".odt")))name="Belge.docx";
    return fs_spare_name(folder,name,s);
}
bool writer_flush(void){
    if(!draft()||!prose.pending)return true;
    const char *error;
    if(write_attached())error=encode(prose.file);
    else{
        char name[FS_NAME];int dir=parent();
        error=spare(dir,name)?store(dir,name):"Bu klasörde yeni dosya oluşturulamadı.";
    }
    if(!error)return true;
    prose.save_at=now+15000;
    toast(S_WARNING,error);return false;
}
bool writer_allow_trash(int id){
    if(prose.file<0||!fs_child(id,prose.file))return true;
    if(!writer_flush())return false;
    prose.file=-1;dirty=true;return true;
}
static void adopt(Draft *d,int source,int flags){
    forget(0);prose.current=prose.history[0]=d;
    prose.count=1;prose.index=0;
    prose.pending=prose.group=false;
    prose.file=prose.original=-1;
    prose.flags=flags;prose.format=OFFICE_DOCX;
    *prose.title=0;
    if(source>=FS_FIRST){
        Node *n=node(source);prose.format=office_kind(source);
        COPY(prose.title,n->name);
        if(n->tag==OWN_WORD&&!flags){
            prose.file=source;prose.revision=file_revision[source];
        }else{
            prose.original=source;prose.source_revision=file_revision[source];
        }
    }
    write_view_reset();write_position(0,false);prose.reflow=true;
}
static bool blank(void){
    Draft *d=page_acquire(sizeof *d);
    if(!d){toast(S_WARNING,"Yazı için yeterli bellek yok.");return false;}
    memset(d,0,sizeof *d);adopt(d,-1,0);return true;
}
void writer_begin(int arg){
    if(!draft()&&!blank())return;
    if(arg>=FS_FIRST&&office_kind(arg)&&node(arg)->type==NODE_WORD&&writer_flush()){
        write_view_reset();office_start(&prose.import,arg,0);
    }
}
bool writer_end(void){
    if(!writer_flush())return false;
    office_close(&prose.import);
    forget(0);write_view_close();
    prose=(Manuscript){.file=-1,.original=-1};return true;
}
void writer_tick(void){
    if(!draft())return;
    if(prose.import.phase){
        office_poll(&prose.import);
        if(prose.import.phase==JOB_READY){
            Draft *d=page_acquire(sizeof *d);
            if(d){
                const OfficeResult *out=prose.import.result;
                memset(d,0,sizeof *d);d->content=out->rich;
                adopt(d,prose.import.source,out->flags);
                logf_("Writer: opened id=%d attached=%d length=%d flags=%d\n",
                    prose.import.source,write_attached(),d->content.length,prose.flags);
            }else toast(S_WARNING,"Belge için yeterli bellek yok.");
            office_close(&prose.import);
        }
        return;
    }
    if(prose.pending&&now>=prose.save_at&&!picker_active())writer_flush();
    if(write_attached()&&strcmp(prose.title,node(prose.file)->name)){COPY(prose.title,node(prose.file)->name);dirty=true;}
    write_view_tick();
}
void write_file(int action){
    switch(action){
        case W_NEW:if(writer_flush())blank();break;
        case W_OPEN:if(writer_flush())picker_open(APP_WRITER,NODE_WORD,parent());break;
        case W_SAVE:case W_SEND:
            if(!write_attached())prose.pending=true;
            if(writer_flush()){
                if(action==W_SAVE)sync_disk();
                else launch(APP_TRANSFER,prose.file);
            }
            break;
        case W_AS:{
            char name[FS_NAME];int dir=parent();
            if(spare(dir,name))picker_save(prose.file,NODE_WORD,dir,name,save_copy);
            else toast(S_WARNING,"Bu klasörde yeni dosya oluşturulamadı.");
            break;
        }
        case W_PRINT:print_rich(*prose.title?prose.title:"Belge",article());break;
        case W_UNDO:case W_REDO:undo(action==W_REDO);break;
    }
}
