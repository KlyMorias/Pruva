/* Each tab owns its request, document, scroll position and history.
 * A paused offer must not block another navigation or lose its connection.
 * Disk writes and the optional image decoder have one owner each. */
#include "pusula.h"
#include "exchange.h"
#include "download.h"

static WebTab store[MAX_TABS],*saving,*image_tab;
static Http *image_request;
WebTab *tabs[MAX_TABS],*tab;
int web_count;

/* The optional queue is per document, never remembered as an origin
 * permission. A new navigation always takes priority. Picture requests
 * never follow redirects or offer a file for download. */
enum { WEB_PREVIEWS=16*1024*1024 };
static int fetch_image,decode_image;
static WebTab *decoding;
static Raster raster;
static u32 held;
static u64 progress_shown;
static void cancel_image(void){
    http_cancel(&image_request);
    image_tab=NULL;fetch_image=0;
}
static void stop_request(WebTab *t){
    if(t==saving){download_cancel();saving=NULL;}
    http_cancel(&t->request);
}
static void cancel_decode(void){
    if(decoding){raster_end(&raster);decoding=NULL;decode_image=0;}
}
void web_pictures(void){
    if(!tab->page||!tab->page->images){toast(S_IMAGE,"Sayfada aynı siteden gösterilebilecek görsel yok.");return;}
    tab->pictures=!tab->pictures;
    if(!tab->pictures){
        if(image_tab==tab)cancel_image();
        if(decoding==tab&&decode_image)cancel_decode();
    }
    tab->reflow=0;dirty=true;
    logf_("Pusula: inline=%d candidates=%d\n",tab->pictures,tab->page->images);
}
static void clear_document(WebTab *t){
    if(decoding==t)cancel_decode();
    if(image_tab==t)cancel_image();
    for(int i=1;i<=t->finished;i++){
        RasterImage *b=t->inline_image+i;
        if(b->pixels){
            held-=align_up(b->width*b->height*4,4096);
            page_release(b->pixels);
        }
        *b=(RasterImage){0};
    }
    t->finished=t->received=0;
    t->pictures=t->preview_pending=t->save_pending=false;
    stop_request(t);
    if(t->page)page_release(t->page);
    if(t->preview)page_release(t->preview);
    if(t->file)page_release(t->file);
    t->file=NULL;t->page=NULL;t->preview=NULL;t->width=t->height=0;
    t->queued=t->find=t->find_all=false;
    t->query_pos=t->scroll=t->extent=t->reflow=t->redirects=0;
    t->control=0;t->draft[0]=0;
    t->link=0;t->match=(Search){0};t->query[0]=t->filename[0]=0;t->saved=-1;
    t->reply=(Response){0};t->problem=NULL;
}
static void queue(WebTab *t,const Address *address){
    if(image_tab==t)cancel_image();
    t->reply=(Response){.addr=*address,.phase=HTTP_RESOLVING};
    t->queued=true;
}
void web_load(const char *url,bool add){
    WebTab *t=tab;
    Address address;
    bool online=*url!=0;
    if(online&&!parse_url(&address,url)){
        toast(S_WARNING,"Geçerli bir web adresi gir.");
        t->focus=t->select_all=true;t->caret=strlen(t->field);
        return;
    }
    clear_document(t);
    if(online)COPY(t->field,address.url);else t->field[0]=0;
    if(add&&strcmp(t->field,t->history[t->index_now])){
        if(t->index_now==COUNT(t->history)-1){
            memmove(t->history,t->history+1,sizeof(t->history)-sizeof(t->history[0]));
            t->index_now--;
        }
        COPY(t->history[++t->index_now],t->field);t->count=t->index_now+1;
    }
    t->focus=!online;t->select_all=false;
    t->caret=strlen(t->field);
    if(online)queue(t,&address);
    dirty=true;
}
int web_index(void){
    for(int i=0;i<web_count;i++)if(tabs[i]==tab)return i;
    return -1;
}
void web_select(int index){
    if(web_count){
        tab=tabs[(index+web_count)%web_count];dirty=true;
        if(image_tab&&image_tab!=tab)cancel_image();
        logf_("Pusula: tab=%d count=%d\n",web_index()+1,web_count);
    }
}
void web_add(const char *url){
    if(web_count>=MAX_TABS){toast(S_INFO,"En fazla altı sekme açabilirsin.");return;}
    for(int i=0;i<MAX_TABS;i++)if(!store[i].open){
        store[i]=(WebTab){.open=true,.count=1,.saved=-1};
        tabs[web_count++]=store+i;
        web_select(web_count-1);web_load(url,true);return;
    }
}
void web_remove(int index){
    if(index<0||index>=web_count)return;
    if(web_count==1){close_app(APP_WEB);return;}
    WebTab *t=tabs[index];bool was_active=t==tab;
    clear_document(t);secure_erase(t,sizeof *t);
    --web_count;
    memmove(tabs+index,tabs+index+1,(web_count-index)*sizeof *tabs);
    tabs[web_count]=NULL;
    web_select(was_active?min(index,web_count-1):web_index());
}
void web_close(void){
    for(int i=0;i<web_count;i++){
        clear_document(tabs[i]);secure_erase(tabs[i],sizeof *tab);
        tabs[i]=NULL;
    }
    tab=NULL;web_count=0;
}
void web_begin(int arg){
    (void)arg;
    if(!web_count)web_add("");
}
static void redirect(WebTab *t,const Response *r){
    Address next;
    if(++t->redirects>5||!resolve_url(&next,&r->addr,r->redirect)){
        t->problem="Sunucunun yönlendirmesi geçersiz.";return;
    }
    if(r->addr.secure&&!next.secure){
        t->problem="Şifresiz bir sayfaya yönlendirme engellendi.";return;
    }
    bool upgrade=!r->addr.secure&&r->addr.port==80&&next.secure&&next.port==443;
    if(strcmp(r->addr.host,next.host)||(!upgrade&&
       (r->addr.secure!=next.secure||r->addr.port!=next.port))){
        if(!t->focus){
            COPY(t->field,next.url);t->focus=t->select_all=true;t->caret=strlen(t->field);
        }
        t->problem="Yeni adresi üst çubuktan incele. Devam için Enter’a bas.";return;
    }
    COPY(t->history[t->index_now],next.url);
    if(!t->focus){COPY(t->field,next.url);t->caret=strlen(t->field);}
    queue(t,&next);
}
/* Do not trust remote filenames or relative path components. An unrecognized
 * MIME type stays a .bin file. We never install or launch a download. */
static void filename(WebTab *t){
    const char *a=t->reply.addr.path,*q=a,*dot=NULL;
    while(*q&&*q!='?'&&*q!='#'){
        if(*q=='/'){a=q+1;dot=NULL;}
        if(*q=='.')dot=q;
        q++;
    }
    if(dot)q=dot;
    int n=0;
    while(a<q&&n<50){
        char ch=*a++;
        if((ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')||ch=='_'||ch=='-')t->filename[n++]=ch;
        else if(n&&t->filename[n-1]!='_')t->filename[n++]='_';
    }
    t->filename[n]=0;
    if(!n)COPY(t->filename,"İndirme");
    CAT(t->filename,*t->reply.suffix?t->reply.suffix:".bin");
}
static void publish(WebTab *t,int index,RasterImage bitmap){
    if(index){
        if(bitmap.pixels){
            u32 size=align_up(bitmap.width*bitmap.height*4,4096);
            if(size>WEB_PREVIEWS-held){page_release(bitmap.pixels);bitmap=(RasterImage){0};}
            else{held+=size;t->received++;}
        }
        t->inline_image[index]=bitmap;
        t->finished=index;
        t->reflow=0;
        logf_("Pusula: pictures complete=%d shown=%d of=%d\n",index,t->received,t->page->images);
    }else{
        t->preview=bitmap.pixels;t->width=bitmap.width;t->height=bitmap.height;
        t->preview_pending=false;
        logf_("Pusula: file ready bytes=%d preview=%d\n",t->reply.length,t->preview!=NULL);
    }
    dirty=true;
}
static void decode(WebTab *t,int index,const void *data,u32 length){
    if(!raster_begin(&raster,data,length,index?660:960,index?372:540)){
        publish(t,index,(RasterImage){0});return;
    }
    decoding=t;
    decode_image=index;
}
static void render_images(void){
    if(decoding){
        RasterImage bitmap={0};
        if(!raster_poll(&raster,&bitmap))return;
        publish(decoding,decode_image,bitmap);
        decoding=NULL;decode_image=0;
    }
    if(tab&&tab->preview_pending)decode(tab,0,tab->file,tab->reply.length);
    else for(int i=0;i<web_count;i++)if(tabs[i]->preview_pending){
        WebTab *t=tabs[i];
        decode(t,0,t->file,t->reply.length);break;
    }
}
static void next_image(void){
    if(!tab||decoding||!tab->pictures||!tab->page||tab->finished==tab->page->images)return;
    int index=tab->finished+1;
    Address address;
    Address *base=&tab->reply.addr;
    if(held>=WEB_PREVIEWS||!parse_url(&address,tab->page->source[index])||
       address.port!=base->port||address.secure!=base->secure||strcmp(address.host,base->host)){
        publish(tab,index,(RasterImage){0});return;
    }
    image_request=http_begin(&address,0);
    if(!image_request){publish(tab,index,(RasterImage){0});return;}
    image_tab=tab;fetch_image=index;
}
static void poll_image(void){
    const Response *r=http_poll(image_request);
    if(r&&r->phase<HTTP_READY)return;
    bool accepted=r&&r->phase==HTTP_READY&&r->download&&r->body&&
        r->length>0&&r->length<=4*1024*1024&&!r->redirect[0]&&
        (!strcmp(r->suffix,".jpg")||!strcmp(r->suffix,".png"));
    if(accepted)decode(image_tab,fetch_image,r->body,r->length);
    else publish(image_tab,fetch_image,(RasterImage){0});
    cancel_image();
}
static void saved(WebTab *t,int id){
    t->saved=id;t->saved_version=file_revision[id];
    Node *file=node(id);
    logf_("Pusula: saved file id=%d type=%d bytes=%u\n",id,file->type,file->len);
    t->save_pending=volume&&!fs_save();
    if(t->save_pending)toast(S_WARNING,"Dosya bu oturumda açık. Disk kaydı doğrulanamadı.");
    else{
        char info[150];FMT(info,"%s  /  %s",node(file->parent)->name,file->name);
        toast(S_CHECK,info);
    }
    dirty=true;
}
static bool store_file(int index,const char *value){
    if(index!=web_index()||!valid_name(value)){
        modal_error("Dosya adı geçersiz.");return false;
    }
    if(tab->reply.streamed){
        if(!tab->request||tab->reply.phase!=HTTP_OFFER){
            modal_error("İndirme isteğinin süresi doldu. Sayfayı yenile.");return false;
        }
        const char *reason=download_begin(value,tab->reply.length);
        if(reason){modal_error(reason);return false;}
        if(!http_accept(tab->request,download_data)){
            download_cancel();modal_error("Bağlantı kapandı. Sayfayı yenile.");return false;
        }
        saving=tab;
        COPY(tab->filename,value);
        tab->reply.phase=HTTP_WAITING;progress_shown=tab->progress_sample=now;
        tab->rate=tab->progress_bytes=0;
        dirty=true;return true;
    }
    if(!tab->file){modal_error("Dosya artık kullanılamıyor.");return false;}
    char name[FS_NAME];
    u32 len=tab->reply.length;
    int type=exchange_detect(value,tab->file,len);
    if(type==NODE_PROGRAM||type==NODE_SONG)type=NODE_BINARY;
    int parent=(type==NODE_PICTURE||type==NODE_VIDEO)?FS_PICTURES:type==NODE_AUDIO?FS_MUSIC:FS_DOCS;
    if(!fs_spare_name(parent,value,name)){modal_error("Klasörde uygun bir ad bulunamadı.");return false;}
    int id=fs_create(parent,type,name);
    if(id<0||!fs_write(id,tab->file,len)){
        if(id>=0){fs_trash(id);fs_remove(id);}
        modal_error("Kopya oluşturulamadı. Disk alanını kontrol et.");return false;
    }
    saved(tab,id);
    return true;
}
void web_pause_file(void){
    if(!tab||tab!=saving||tab->reply.phase!=HTTP_WAITING)return;
    bool paused=!tab->reply.paused;
    if(!http_pause(tab->request,paused))return;
    tab->reply.paused=paused;
    tab->progress_sample=now;
    tab->progress_bytes=tab->reply.received;
    tab->rate=0;dirty=true;
}
void web_keep_file(void){
    if(!tab->file&&tab->reply.phase!=HTTP_OFFER)return;
    if(tab->reply.streamed&&transfer_busy()){
        toast(S_INFO,"Önce devam eden dosya aktarımını bitir.");return;
    }
    const char *info=tab->reply.addr.secure?"Yeni bir kopya eklenecek. Mevcut dosyaların üzerine yazılmaz.":
        "Kaynak şifresiz HTTP kullanıyor. Yalnızca güvendiğin dosyaları kaydet.";
    prompt("Dosyayı kaydet",info,tab->filename,"Kaydet",web_index(),store_file);
}
static void complete(WebTab *t,const Response *r){
    if(!r||r->phase==HTTP_IDLE){
        t->problem=r?"Bağlantı ayarı değişti. Sayfayı yeniden yükle.":"Bağlantı için yeterli bellek yok.";
        t->reply.phase=HTTP_ERROR;
    }else{
        t->reply=*r;t->reply.body=NULL;
        if(r->phase==HTTP_READY){
            if(*r->redirect)redirect(t,r);
            else if(r->streamed){
                int id=t==saving?download_finish():-1;
                if(id<0)t->problem="İndirme tamamlanamadı. Disk alanını ve dosya sayısını kontrol et.";
                else saved(t,id);
            }else if(r->download){
                t->file=http_take_file(t->request);
                if(t->file){
                    filename(t);t->preview_pending=true;
                }else t->problem="Dosya için yeterli bellek yok.";
            }else{
                t->page=page_acquire(sizeof *t->page);
                if(!t->page)t->problem="Belge için yeterli bellek yok.";
                else {
                    read_article(t->page,r);
                    logf_("Reader: %d words, %d links\n",t->page->count,t->page->nlinks);
                }
            }
        }
    }
    stop_request(t);dirty=true;
}
static void poll_tab(WebTab *t){
    if(t->queued){
        t->queued=false;
        /* Inline pictures and redirects to another origin never get a
         * disk sink. An offer alone does not reserve the writer. */
        u32 limit=volume&&!fs_failed&&!fs_locked&&fs_store_capacity()?FS_FILE_LIMIT:0;
        t->request=http_begin(&t->reply.addr,limit);
        if(!t->request){complete(t,NULL);return;}
    }
    if(!t->request)return;
    const Response *r=http_poll(t->request);
    if(!r||r->phase==HTTP_IDLE||r->phase>=HTTP_READY)complete(t,r);
    else if(r->phase==HTTP_OFFER){
        if(t->reply.phase!=HTTP_OFFER){
            t->reply=*r;t->reply.body=NULL;
            filename(t);dirty=true;
        }
    }else if(r->streamed){
        t->reply.received=r->received;
        if(!r->paused&&now-t->progress_sample>=750){
            u64 ms=now-t->progress_sample;
            t->rate=(u32)(((u64)r->received-t->progress_bytes)*1000/ms);
            t->progress_bytes=r->received;t->progress_sample=now;
        }
        if(!r->paused&&now-progress_shown>=150){progress_shown=now;dirty=true;}
    }else if(r->phase!=t->reply.phase){t->reply.phase=r->phase;dirty=true;}
}
void web_tick(void){
    render_images();
    /* The selected tab gets first use of free memory. Every other tab
     * still receives a bounded pump, including a held download offer. */
    if(tab)poll_tab(tab);
    for(int i=0;i<web_count;i++)if(tabs[i]!=tab)poll_tab(tabs[i]);
    if(image_request){
        /* A different tab may have started a preview while this picture
         * was in flight. Wait for the single decoder to become available. */
        if(!decoding)poll_image();
    }else next_image();
}
