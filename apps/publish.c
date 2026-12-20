/* A new, uniquely named local PDF. Never mutate the document being viewed.
 * The FAT exchange remains a separate, explicit action. */
#include "apps.h"
#include "print.h"
#include "publish.h"
static void publish(const char *name,const char *note,CalcTable *table,const Color *image,int w,int h,const RichText *prose){
    char title[FS_NAME];COPY(title,name);
    char *last=strrchr(title,'.');
    if(last&&last!=title)*last=0;
    while(*title&&title[strlen(title)-1]==' ')title[strlen(title)-1]=0;
    if(!*title)COPY(title,"Belge");
    size_t font_size;
    const u8 *font=font_binary(F_DEJAVU,&font_size);
    Publication doc={.output=page_acquire(FS_WHOLE),.capacity=FS_WHOLE,.font=font,.font_bytes=font_size};
    if(!doc.output){toast(S_WARNING,"PDF için yeterli boş bellek yok.");return;}
    bool ok=prose?publish_rich(&doc,title,prose):note?publish_text(&doc,title,note):table?publish_cells(&doc,title,table,sheet_extent(table->data)):
        publish_image(&doc,title,image,w,h);
    int id=-1;
    if(ok){
        char stem[FS_NAME-10];COPY(stem,title);
        id=fs_unique(FS_DOCS,NODE_PDF,stem,".pdf");
        if(id>=0&&!fs_write(id,doc.output,doc.bytes)){fs_trash(id);fs_remove(id);id=-1;}
    }
    page_release(doc.output);
    if(id<0){toast(S_WARNING,ok?"PDF kaydedilemedi. Belgeler’deki alanı kontrol et.":"PDF oluşturulamadı. Boyut sınırı 8 MiB.");return;}
    logf_("Print: PDF id=%d pages=%u bytes=%u replacement=%u\n",id,doc.pages,doc.bytes,doc.substituted);
    launch(APP_PAPER,id);
    if(doc.substituted)toast(S_WARNING,"PDF kaydedildi. Bazı karakterlerin çizimi bulunamadı.");
    else toast(S_PAPER,volume?"PDF Belgeler’e kaydedildi.":"PDF Belgeler’e eklendi. Oturum geçici.");
}
void print_note(const char *name,const char *text){publish(name,text,NULL,NULL,0,0,NULL);}
void print_table(const char *name,CalcTable *table){publish(name,NULL,table,NULL,0,0,NULL);}
void print_image(const char *name,const u32 *pixels,int w,int h){publish(name,NULL,NULL,pixels,w,h,NULL);}
void print_rich(const char *name,const RichText *doc){publish(name,NULL,NULL,NULL,0,0,doc);}
