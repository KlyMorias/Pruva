#include "version.h"
/* Independent, cancellable HTTP/1.1 GETs. No ambient credentials, cookies,
 * password submissions or external subresource fetches. NIC callbacks enqueue
 * data only. The renderer never runs in a stack callback. */
#include "http.h"
#include "network.h"
#include "platform.h"
#include "lwip/tcp.h"
#include "lwip/dns.h"
#include "bearssl.h"
#include <anchors.inc>

/* BearSSL holds pointers into its context. Keep each request at one
 * stable address until it is detached from the raw TCP callbacks. */
struct Http {
    Http *next;
    Response response;
    Frame frame;
    char *body;
    char request[URL_SIZE+512];
    int sent,want;
    u64 token;
    struct tcp_pcb *conn;
    u64 start,last,hold;
    bool lost,fin,connected,resolved;
    ip_addr_t server;
    u8 queue[65536];
    u32 head,avail;
    br_ssl_client_context client;
    br_x509_minimal_context cert;
    u8 iobuf[BR_SSL_BUFSIZE_BIDI];
};
static Http *active;
static u64 serial;
static bool loading(const Http *h){
    return h->response.phase>HTTP_IDLE&&h->response.phase<HTTP_READY;
}

static void drop(Http *h,bool abort){
    if(!h->conn)return;
    tcp_arg(h->conn,NULL);
    tcp_recv(h->conn,NULL);
    tcp_err(h->conn,NULL);
    if(abort||tcp_close(h->conn)!=ERR_OK)tcp_abort(h->conn);
    h->conn=NULL;
}
void http_cancel(Http **owner){
    Http *h=*owner;
    if(!h)return;
    *owner=NULL;
    Http **link=&active;
    while(*link&&*link!=h)link=&(*link)->next;
    if(!*link)return;
    *link=h->next;
    drop(h,true);
    /* page_release clears the TLS keys, receive queue and pending reply. */
    if(h->body)page_release(h->body);
    page_release(h);
}
void *http_take_file(Http *h){
    if(!h||!h->body||h->response.phase!=HTTP_READY||!h->response.download||h->response.streamed||!h->response.body)return NULL;
    memmove(h->body,h->response.body,h->response.length+1);
    char *owned=h->body;
    if(!page_trim(owned,h->response.length+1))return NULL;
    h->frame=(Frame){0};h->body=NULL;h->response.body=NULL;
    return owned;
}
static void failure(Http *h,const char *error){
    h->response.error=error;h->response.paused=false;
    h->response.phase=HTTP_ERROR;
    logf_("Pusula: %s\n",error);
    drop(h,true);
}
void http_disconnect(void){
    for(Http *h=active;h;h=h->next)
        if(loading(h))failure(h,"Bağlantı ayarı değişti. Sayfayı yeniden yükle.");
}
static void on_error(void *arg,err_t err){
    Http *h=arg;(void)err;
    h->conn=NULL;h->lost=true;
}
static err_t receive(void *arg,struct tcp_pcb *pcb,struct pbuf *p,err_t err){
    Http *h=arg;(void)pcb;(void)err;
    if(!p){h->fin=true;return ERR_OK;}
    u32 tail=(h->head+h->avail)%sizeof(h->queue);
    if(p->tot_len>sizeof(h->queue)-h->avail)return ERR_MEM;
    u16 n=min(p->tot_len,sizeof(h->queue)-tail);
    pbuf_copy_partial(p,h->queue+tail,n,0);
    if(n<p->tot_len)pbuf_copy_partial(p,h->queue,p->tot_len-n,n);
    h->avail+=p->tot_len;
    pbuf_free(p);
    h->last=millis();
    return ERR_OK;
}
static int drain(Http *h,void *to,int n){
    int count=min(n,min(h->avail,sizeof(h->queue)-h->head));
    if(!count)return 0;
    memcpy(to,h->queue+h->head,count);
    h->avail-=count;
    h->head=(h->head+count)%sizeof(h->queue);
    if(h->conn)tcp_recved(h->conn,count);
    return count;
}
static int send_bytes(Http *h,const void *s,int n){
    if(!h->conn)return 0;
    n=min(n,tcp_sndbuf(h->conn));
    if(n<=0||tcp_write(h->conn,s,n,TCP_WRITE_FLAG_COPY)!=ERR_OK)return 0;
    tcp_output(h->conn);
    return n;
}

static err_t established(void *arg,struct tcp_pcb *pcb,err_t err){
    Http *h=arg;(void)pcb;
    if(err!=ERR_OK)h->lost=true;
    else h->connected=true;
    return ERR_OK;
}
static void lookup_done(const char *name,const ip_addr_t *answer,void *arg){
    (void)name;
    /* A late resolver callback must never dereference a freed request or
     * select a new request whose allocation reused the same address. */
    Http *h=active;
    while(h&&h->token!=(u64)arg)h=h->next;
    if(!h||h->response.phase!=HTTP_RESOLVING)return;
    if(answer){h->server=*answer;h->resolved=true;}
    else h->lost=true;
}
static bool init_tls(Http *h){
    static const u16 suites[]={
        BR_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256,
        BR_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
        BR_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,
        BR_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256,
        BR_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384,
        BR_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384
    };
    u8 seed[48];
    if(!net_entropy(seed,sizeof(seed))){
        failure(h,"HTTPS için işlemcinin rastgele sayı özelliği (RDRAND) gerekli.");
        return false;
    }
    br_ssl_client_init_full(&h->client,&h->cert,anchors,COUNT(anchors));
    br_ssl_engine_set_versions(&h->client.eng,BR_TLS12,BR_TLS12);
    br_ssl_engine_set_suites(&h->client.eng,suites,COUNT(suites));
    br_ssl_engine_add_flags(&h->client.eng,BR_OPT_NO_RENEGOTIATION);
    br_ssl_engine_set_buffer(&h->client.eng,h->iobuf,sizeof(h->iobuf),1);
    br_ssl_engine_inject_entropy(&h->client.eng,seed,sizeof(seed));
    memset(seed,0,sizeof(seed));
    Date d=get_date(0);
    u32 days=719528+d.day-1;
    for(int i=1970;i<d.year;i++)days+=337+month_days(i,2);
    for(int i=1;i<d.month;i++)days+=month_days(d.year,i);
    br_x509_minimal_set_time(&h->cert,days,d.hour*3600+d.minute*60+d.second);
    if(!br_ssl_client_reset(&h->client,h->response.addr.host,0)){
        failure(h,"Şifreli bağlantı başlatılamadı.");
        return false;
    }
    return true;
}

Http *http_begin(const Address *addr,u32 offer_limit){
    Address copy=*addr;
    Http *h=page_acquire(sizeof *h);
    if(!h)return NULL;
    memset(h,0,sizeof *h);
    h->token=++serial;
    h->next=active;active=h;
    h->response.addr=copy;
    if(!net.connected){
        failure(h,"Bir ağ bağlantısı bulunamadı.");
        return h;
    }
    if(copy.secure&&!init_tls(h))return h;
    size_t available=page_largest();
    int capacity=available>REPLY_LIMIT?REPLY_LIMIT:available>HTTP_DOCUMENT?HTTP_DOCUMENT:384*1024;
    h->body=page_acquire(capacity+1);
    if(!h->body){failure(h,"Yanıt için kullanılabilir bellek yetersiz.");return h;}
    h->frame=(Frame){.bytes=h->body,.capacity=capacity};
    if(offer_limit<=INT32_MAX)h->frame.offer_limit=offer_limit;
    h->start=h->last=millis();
    h->want=FMT(h->request,"GET %s HTTP/1.1\r\nHost: %s\r\n"
        "User-Agent: Pruva-Pusula/" PRUVA_VERSION "\r\nAccept: text/html, text/plain, application/xhtml+xml, */*;q=0.5\r\n"
        "Accept-Encoding: gzip, identity\r\nConnection: close\r\n\r\n",copy.path,copy.authority);
    h->response.phase=HTTP_RESOLVING;
    err_t status=dns_gethostbyname(copy.host,&h->server,lookup_done,(void*)(u64)h->token);
    if(status==ERR_OK)h->resolved=true;
    else if(status!=ERR_INPROGRESS)h->lost=true;
    return h;
}
bool http_accept(Http *h,HttpConsume consume){
    if(!h||h->response.phase!=HTTP_OFFER||!h->response.streamed||!consume||h->lost||!h->conn||!net.connected)return false;
    h->frame.consume=consume;
    h->response.phase=HTTP_WAITING;
    h->start=h->last=millis();
    /* The buffered prefix is consumed by the next pump, never in the
     * confirmation callback. TCP backpressure protects a paused offer. */
    return true;
}
/* Pause the existing socket without Range retries or a second GET. The
 * receive window fills naturally and no bytes reach the writer on hold. */
bool http_pause(Http *h,bool paused){
    if(!h||h->response.phase!=HTTP_WAITING||!h->response.streamed||
       !h->frame.consume||!net.connected||h->lost||!h->conn)return false;
    if(h->response.paused==paused)return true;
    u64 t=millis();
    if(paused)h->hold=t;
    else{
        if(t-h->hold>=120000)return false;
        h->last=t;
    }
    h->response.paused=paused;
    logf_("Pusula: transfer %s received=%d\n",paused?"paused":"resumed",h->response.received);
    return true;
}
static bool parse(Http *h,bool eof){
    ParseResult rc=parse_response(&h->frame,&h->response,eof);
    if(rc==RESP_OFFER){
        h->response.phase=HTTP_OFFER;
        h->start=millis();
        int window=h->frame.header+sizeof h->queue;
        if(window<h->frame.capacity&&h->frame.used<=window&&page_trim(h->body,window+1))h->frame.capacity=window;
        logf_("Pusula: download offer bytes=%d\n",h->response.length);
        return true;
    }
    if(rc==RESP_DONE){
        logf_("Pusula: %s %d / %d bytes\n",h->response.addr.secure?"HTTPS":"HTTP",h->response.status,h->response.length);
        h->response.phase=HTTP_READY;
        drop(h,false);
    }else if(rc==RESP_INVALID)failure(h,h->response.error?h->response.error:"Sunucudan eksik veya geçersiz yanıt geldi.");
    else if(h->frame.used==h->frame.capacity)failure(h,"Yanıt için kullanılabilir alan doldu.");
    return !loading(h);
}
static void tls_pump(Http *h){
    br_ssl_engine_context *eng=&h->client.eng;
    for(int i=0;i<96;i++){
        unsigned st=br_ssl_engine_current_state(eng);
        size_t n;
        if(st&BR_SSL_CLOSED){
            int err=br_ssl_engine_last_error(eng);
            if(err==BR_ERR_OK)parse(h,true);
            else{
                logf_("Pusula: TLS error %d\n",err);
                if(err==BR_ERR_X509_EXPIRED)failure(h,"Sertifika tarihi uyuşmuyor. Bilgisayarın tarihini kontrol et.");
                else if(err>=BR_ERR_X509_INVALID_VALUE&&err<=BR_ERR_X509_NOT_TRUSTED)
                    failure(h,"Sitenin sertifikası doğrulanamadı. Bağlantı kesildi.");
                else failure(h,"TLS 1.2 bağlantısı kurulamadı.");
            }
            return;
        }
        if(st&BR_SSL_RECVAPP){
            const u8 *buf=br_ssl_engine_recvapp_buf(eng,&n);
            int take=min(n,h->frame.capacity-h->frame.used);
            memcpy(h->frame.bytes+h->frame.used,buf,take);
            h->frame.used+=take;
            if(take)br_ssl_engine_recvapp_ack(eng,take);
            if(parse(h,false))return;
            continue;
        }
        if(st&BR_SSL_SENDREC){
            const u8 *buf=br_ssl_engine_sendrec_buf(eng,&n);
            int written=send_bytes(h,buf,n);
            if(written){br_ssl_engine_sendrec_ack(eng,written);continue;}
        }
        if((st&BR_SSL_SENDAPP)&&h->sent<h->want){
            u8 *buf=br_ssl_engine_sendapp_buf(eng,&n);
            int len=min(n,h->want-h->sent);
            memcpy(buf,h->request+h->sent,len);
            h->sent+=len;
            br_ssl_engine_sendapp_ack(eng,len);
            br_ssl_engine_flush(eng,0);
            h->response.phase=HTTP_WAITING;
            continue;
        }
        if((st&BR_SSL_RECVREC)&&h->avail){
            u8 *buf=br_ssl_engine_recvrec_buf(eng,&n);
            int len=drain(h,buf,n);
            if(len){br_ssl_engine_recvrec_ack(eng,len);continue;}
        }
        if(!h->avail&&h->fin)failure(h,"Şifreli aktarım tamamlanmadan bağlantı kapandı.");
        return;
    }
}
static void pump(Http *h){
    if(!loading(h))return;
    if(!net.connected){failure(h,"Ağ bağlantısı kesildi.");return;}
    if(h->lost){failure(h,h->response.phase==HTTP_RESOLVING?"Alan adı bulunamadı.":"Sunucuyla bağlantı kurulamadı.");return;}
    if(h->response.phase==HTTP_OFFER){
        if(!h->response.addr.secure&&h->fin&&h->avail+(u32)(h->frame.used-h->frame.header)<(u32)h->response.length)
            failure(h,"Sunucu indirmeyi tamamlamadan bağlantıyı kapattı.");
        else if(millis()-h->start>120000)failure(h,"İndirme onayı zaman aşımına uğradı. Yeniden yükle.");
        return;
    }
    if(h->response.paused){
        if(millis()-h->hold>=120000||millis()-h->start>1800000)
            failure(h,"Duraklatma süresi doldu. İndirmeyi yeniden başlat.");
        return;
    }
    if(millis()-h->last>(h->response.streamed?30000u:12000u)||millis()-h->start>(h->response.streamed?1800000u:40000u)){
        failure(h,"Sunucu zamanında yanıt vermedi.");return;
    }
    if(h->response.streamed&&h->frame.used>h->frame.header&&parse(h,false))return;
    if(h->response.phase==HTTP_RESOLVING){
        if(!h->resolved)return;
        h->conn=tcp_new();
        if(!h->conn){failure(h,"Yeni bağlantı açılamadı.");return;}
        tcp_arg(h->conn,h);tcp_recv(h->conn,receive);tcp_err(h->conn,on_error);
        h->response.phase=HTTP_CONNECTING;
        if(tcp_connect(h->conn,&h->server,h->response.addr.port,established)!=ERR_OK)failure(h,"Sunucuya ulaşılamadı.");
        return;
    }
    if(!h->connected)return;
    if(h->response.phase==HTTP_CONNECTING)h->response.phase=h->response.addr.secure?HTTP_TLS:HTTP_WAITING;
    if(h->response.addr.secure){tls_pump(h);return;}
    if(h->sent<h->want)h->sent+=send_bytes(h,h->request+h->sent,h->want-h->sent);
    while(h->avail){
        int n=drain(h,h->frame.bytes+h->frame.used,h->frame.capacity-h->frame.used);
        h->frame.used+=n;
        if(parse(h,false))return;
    }
    if(h->fin)parse(h,true);
}

const Response *http_poll(Http *h){
    if(!h)return NULL;
    pump(h);
    return &h->response;
}
