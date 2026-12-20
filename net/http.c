#include "version.h"
/* One cancellable HTTP/1.1 GET at a time. No ambient credentials, cookies,
 * password submissions or external subresource fetches. NIC callbacks enqueue
 * data only. The renderer never runs in a stack callback. */
#include "http.h"
#include "network.h"
#include "platform.h"
#include "lwip/tcp.h"
#include "lwip/dns.h"
#include "bearssl.h"
#include <anchors.inc>

Response response;
static Frame frame;
static char *body;
static char request[URL_SIZE+512];
static int sent,want;
static u32 token;
static struct tcp_pcb *conn;
static u64 start,last;
static bool lost,fin,connected,resolved;
static ip_addr_t server;
static u8 queue[65536];
static u32 head,avail;
static br_ssl_client_context client;
static br_x509_minimal_context cert;
static u8 iobuf[BR_SSL_BUFSIZE_BIDI];

static void drop(bool abort){
    if(!conn)return;
    tcp_arg(conn,NULL);
    tcp_recv(conn,NULL);
    tcp_err(conn,NULL);
    if(abort||tcp_close(conn)!=ERR_OK)tcp_abort(conn);
    conn=NULL;
}
void http_cancel(void){
    token++;
    drop(true);
    if(body){page_release(body);body=NULL;}
    frame=(Frame){0};
    response=(Response){0};
    memset(&client,0,sizeof(client));
    memset(iobuf,0,sizeof(iobuf));
}
void *http_take_file(void){
    if(!body||response.phase!=HTTP_READY||!response.download||response.streamed||!response.body)return NULL;
    memmove(body,response.body,response.length+1);
    char *owned=body;
    if(!page_trim(owned,response.length+1))return NULL;
    frame=(Frame){0};body=NULL;response.body=NULL;
    return owned;
}
static void failure(const char *error){
    response.error=error;
    response.phase=HTTP_ERROR;
    logf_("Pusula: %s\n",error);
    drop(true);
}
static void on_error(void *arg,err_t err){
    (void)arg;(void)err;
    conn=NULL;lost=true;
}
static err_t receive(void *arg,struct tcp_pcb *pcb,struct pbuf *p,err_t err){
    (void)arg;(void)pcb;(void)err;
    if(!p){fin=true;return ERR_OK;}
    u32 tail=(head+avail)%sizeof(queue);
    if(p->tot_len>sizeof(queue)-avail)return ERR_MEM;
    u16 n=min(p->tot_len,sizeof(queue)-tail);
    pbuf_copy_partial(p,queue+tail,n,0);
    if(n<p->tot_len)pbuf_copy_partial(p,queue,p->tot_len-n,n);
    avail+=p->tot_len;
    pbuf_free(p);
    last=millis();
    return ERR_OK;
}
static int drain(void *to,int n){
    int count=min(n,min(avail,sizeof(queue)-head));
    if(!count)return 0;
    memcpy(to,queue+head,count);
    avail-=count;
    head=(head+count)%sizeof(queue);
    if(conn)tcp_recved(conn,count);
    return count;
}
static int send_bytes(const void *s,int n){
    if(!conn)return 0;
    n=min(n,tcp_sndbuf(conn));
    if(n<=0||tcp_write(conn,s,n,TCP_WRITE_FLAG_COPY)!=ERR_OK)return 0;
    tcp_output(conn);
    return n;
}

static err_t established(void *arg,struct tcp_pcb *pcb,err_t err){
    (void)arg;(void)pcb;
    if(err!=ERR_OK)lost=true;
    else connected=true;
    return ERR_OK;
}
static void lookup_done(const char *name,const ip_addr_t *answer,void *arg){
    (void)name;
    if((u64)arg!=token||response.phase!=HTTP_RESOLVING)return;
    if(answer){server=*answer;resolved=true;}
    else lost=true;
}
static bool init_tls(void){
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
        failure("HTTPS için işlemcinin rastgele sayı özelliği (RDRAND) gerekli.");
        return false;
    }
    br_ssl_client_init_full(&client,&cert,anchors,COUNT(anchors));
    br_ssl_engine_set_versions(&client.eng,BR_TLS12,BR_TLS12);
    br_ssl_engine_set_suites(&client.eng,suites,COUNT(suites));
    br_ssl_engine_add_flags(&client.eng,BR_OPT_NO_RENEGOTIATION);
    br_ssl_engine_set_buffer(&client.eng,iobuf,sizeof(iobuf),1);
    br_ssl_engine_inject_entropy(&client.eng,seed,sizeof(seed));
    memset(seed,0,sizeof(seed));
    Date d=get_date(0);
    u32 days=719528+d.day-1;
    for(int i=1970;i<d.year;i++)days+=337+month_days(i,2);
    for(int i=1;i<d.month;i++)days+=month_days(d.year,i);
    br_x509_minimal_set_time(&cert,days,d.hour*3600+d.minute*60+d.second);
    if(!br_ssl_client_reset(&client,response.addr.host,0)){
        failure("Şifreli bağlantı başlatılamadı.");
        return false;
    }
    return true;
}

bool http_begin(const Address *addr){
    Address copy=*addr;
    http_cancel();
    response.addr=copy;
    if(!net.connected){
        failure("Bir ağ bağlantısı bulunamadı.");
        return false;
    }
    if(copy.secure&&!init_tls())return false;
    size_t available=page_largest();
    int capacity=available>REPLY_LIMIT?REPLY_LIMIT:available>HTTP_DOCUMENT?HTTP_DOCUMENT:384*1024;
    body=page_acquire(capacity+1);
    if(!body){failure("Yanıt için kullanılabilir bellek yetersiz.");return false;}
    frame=(Frame){.bytes=body,.capacity=capacity};
    head=avail=sent=0;
    fin=lost=connected=resolved=false;
    start=last=millis();
    want=FMT(request,"GET %s HTTP/1.1\r\nHost: %s\r\n"
        "User-Agent: Pruva-Pusula/" PRUVA_VERSION "\r\nAccept: text/html, text/plain, application/xhtml+xml, */*;q=0.5\r\n"
        "Accept-Encoding: gzip, identity\r\nConnection: close\r\n\r\n",copy.path,copy.authority);
    response.phase=HTTP_RESOLVING;
    err_t status=dns_gethostbyname(copy.host,&server,lookup_done,(void*)(u64)token);
    if(status==ERR_OK)resolved=true;
    else if(status!=ERR_INPROGRESS)lost=true;
    return true;
}
void http_offer_limit(u32 bytes){
    if(response.phase==HTTP_RESOLVING&&bytes<=INT32_MAX)frame.offer_limit=bytes;
}
bool http_accept(HttpConsume consume){
    if(response.phase!=HTTP_OFFER||!response.streamed||!consume||lost||!conn||!net.connected)return false;
    frame.consume=consume;
    response.phase=HTTP_WAITING;
    start=last=millis();
    /* The buffered prefix is consumed by the next pump, never in the
     * confirmation callback. TCP backpressure protects a paused offer. */
    return true;
}
static bool parse(bool eof){
    ParseResult rc=parse_response(&frame,&response,eof);
    if(rc==RESP_OFFER){
        response.phase=HTTP_OFFER;
        start=millis();
        int window=frame.header+sizeof queue;
        if(window<frame.capacity&&frame.used<=window&&page_trim(body,window+1))frame.capacity=window;
        logf_("Pusula: download offer bytes=%d\n",response.length);
        return true;
    }
    if(rc==RESP_DONE){
        logf_("Pusula: %s %d / %d bytes\n",response.addr.secure?"HTTPS":"HTTP",response.status,response.length);
        response.phase=HTTP_READY;
        drop(false);
    }else if(rc==RESP_INVALID)failure(response.error?response.error:"Sunucudan eksik veya geçersiz yanıt geldi.");
    else if(frame.used==frame.capacity)failure("Yanıt için kullanılabilir alan doldu.");
    return !http_loading();
}
static void tls_pump(void){
    br_ssl_engine_context *eng=&client.eng;
    for(int i=0;i<96;i++){
        unsigned st=br_ssl_engine_current_state(eng);
        size_t n;
        if(st&BR_SSL_CLOSED){
            int err=br_ssl_engine_last_error(eng);
            if(err==BR_ERR_OK)parse(true);
            else{
                logf_("Pusula: TLS error %d\n",err);
                if(err==BR_ERR_X509_EXPIRED)failure("Sertifika tarihi uyuşmuyor. Bilgisayarın tarihini kontrol et.");
                else if(err>=BR_ERR_X509_INVALID_VALUE&&err<=BR_ERR_X509_NOT_TRUSTED)
                    failure("Sitenin sertifikası doğrulanamadı. Bağlantı kesildi.");
                else failure("TLS 1.2 bağlantısı kurulamadı.");
            }
            return;
        }
        if(st&BR_SSL_RECVAPP){
            const u8 *buf=br_ssl_engine_recvapp_buf(eng,&n);
            int take=min(n,frame.capacity-frame.used);
            memcpy(frame.bytes+frame.used,buf,take);
            frame.used+=take;
            if(take)br_ssl_engine_recvapp_ack(eng,take);
            if(parse(false))return;
            continue;
        }
        if(st&BR_SSL_SENDREC){
            const u8 *buf=br_ssl_engine_sendrec_buf(eng,&n);
            int written=send_bytes(buf,n);
            if(written){br_ssl_engine_sendrec_ack(eng,written);continue;}
        }
        if((st&BR_SSL_SENDAPP)&&sent<want){
            u8 *buf=br_ssl_engine_sendapp_buf(eng,&n);
            int len=min(n,want-sent);
            memcpy(buf,request+sent,len);
            sent+=len;
            br_ssl_engine_sendapp_ack(eng,len);
            br_ssl_engine_flush(eng,0);
            response.phase=HTTP_WAITING;
            continue;
        }
        if((st&BR_SSL_RECVREC)&&avail){
            u8 *buf=br_ssl_engine_recvrec_buf(eng,&n);
            int len=drain(buf,n);
            if(len){br_ssl_engine_recvrec_ack(eng,len);continue;}
        }
        if(!avail&&fin)failure("Şifreli aktarım tamamlanmadan bağlantı kapandı.");
        return;
    }
}
void http_pump(void){
    if(!http_loading())return;
    if(!net.connected){failure("Ağ bağlantısı kesildi.");return;}
    if(lost){failure(response.phase==HTTP_RESOLVING?"Alan adı bulunamadı.":"Sunucuyla bağlantı kurulamadı.");return;}
    if(response.phase==HTTP_OFFER){
        if(!response.addr.secure&&fin&&avail+(u32)(frame.used-frame.header)<(u32)response.length)
            failure("Sunucu indirmeyi tamamlamadan bağlantıyı kapattı.");
        else if(millis()-start>120000)failure("İndirme onayı zaman aşımına uğradı. Yeniden yükle.");
        return;
    }
    if(millis()-last>(response.streamed?30000u:12000u)||millis()-start>(response.streamed?1800000u:40000u)){
        failure("Sunucu zamanında yanıt vermedi.");return;
    }
    if(response.streamed&&frame.used>frame.header&&parse(false))return;
    if(response.phase==HTTP_RESOLVING){
        if(!resolved)return;
        conn=tcp_new();
        if(!conn){failure("Yeni bağlantı açılamadı.");return;}
        tcp_recv(conn,receive);tcp_err(conn,on_error);
        response.phase=HTTP_CONNECTING;
        if(tcp_connect(conn,&server,response.addr.port,established)!=ERR_OK)failure("Sunucuya ulaşılamadı.");
        return;
    }
    if(!connected)return;
    if(response.phase==HTTP_CONNECTING)response.phase=response.addr.secure?HTTP_TLS:HTTP_WAITING;
    if(response.addr.secure){tls_pump();return;}
    if(sent<want)sent+=send_bytes(request+sent,want-sent);
    while(avail){
        int n=drain(frame.bytes+frame.used,frame.capacity-frame.used);
        frame.used+=n;
        if(parse(false))return;
    }
    if(fin)parse(true);
}
