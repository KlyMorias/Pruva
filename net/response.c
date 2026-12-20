#include "http.h"
#include "inflate.h"

/* Input has one extra byte of storage for a terminating zero. Never hand the
 * renderer partially authenticated records or a partial HTTP message. */
static bool eq(const char *s,const char *lower){
    for(;*lower;lower++,s++){
        int c=(*s>='A'&&*s<='Z')?*s+32:*s;
        if(c!=*lower)return false;
    }
    return !*s;
}
static char *trim(char *s){
    while(*s==' '||*s=='\t')s++;
    int n=strlen(s);
    while(n&&(s[n-1]==' '||s[n-1]=='\t'))s[--n]=0;
    return s;
}
static bool parse_header(Frame *f,Response *r){
    char *s=f->bytes;
    char *line=strstr(s,"\r\n");
    if(!line||line-s<12||(strncmp(s,"HTTP/1.1 ",9)&&strncmp(s,"HTTP/1.0 ",9)))return false;
    r->status=0;
    for(int i=9;i<12;i++){
        if(s[i]<'0'||s[i]>'9')return false;
        r->status=r->status*10+s[i]-'0';
    }
    if(r->status<200||r->status>599)return false;
    r->html=true;r->gzip=false;
    f->content_len=-1;
    bool text=true,encoding_seen=false,type_seen=false,attachment=false,location_seen=false,ranged=false;
    s=line+2;
    while(s<f->bytes+f->header-2){
        line=strstr(s,"\r\n");
        if(!line)return false;
        *line=0;
        char *p=strchr(s,':');
        if(!p||p==s)return false;
        *p++=0;
        p=trim(p);
        if(eq(s,"content-length")){
            if(f->content_len>=0||!*p)return false;
            int n=0;
            for(;*p;p++){
                if(*p<'0'||*p>'9'||n>(INT32_MAX-(*p-'0'))/10)return false;
                n=n*10+(*p-'0');
            }
            f->content_len=n;
        }else if(eq(s,"content-range")){
            ranged=true;
        }else if(eq(s,"transfer-encoding")){
            if(f->chunked||!eq(p,"chunked"))return false;
            f->chunked=true;
        }else if(eq(s,"content-disposition")){
            char *sep=strchr(p,';');
            if(sep)*sep=0;
            if(eq(trim(p),"attachment"))attachment=true;
        }else if(eq(s,"content-type")){
            if(type_seen)return false;
            type_seen=true;
            char *sep=strchr(p,';');
            if(sep)*sep=0;
            p=trim(p);
            r->html=eq(p,"text/html")||eq(p,"application/xhtml+xml");
            text=r->html||eq(p,"text/plain")||eq(p,"text/markdown")||eq(p,"application/json");
            const char *const suffix[][2]={{"image/jpeg",".jpg"},{"image/png",".png"},
                {"image/bmp",".bmp"},{"audio/wav",".wav"},{"audio/x-wav",".wav"},
                {"audio/mpeg",".mp3"},{"audio/flac",".flac"},{"audio/x-flac",".flac"},{"video/mp4",".mp4"},{"video/x-msvideo",".avi"},{"video/avi",".avi"},{"application/zip",".zip"},
                {"application/x-zip-compressed",".zip"},{"application/pdf",".pdf"},
                {"text/csv",".csv"},{"text/tab-separated-values",".tsv"},{"text/plain",".txt"},
                {"text/markdown",".md"},{"application/json",".json"}};
            for(int k=0;k<COUNT(suffix);k++)if(eq(p,suffix[k][0]))COPY(r->suffix,suffix[k][1]);
        }else if(eq(s,"content-encoding")){
            if(encoding_seen)return false;
            encoding_seen=true;
            if(eq(p,"gzip")||eq(p,"x-gzip"))r->gzip=true;
            else if(!eq(p,"identity"))return false;
        }
        else if(eq(s,"location")){
            if(location_seen||strlen(p)>=sizeof(r->redirect))return false;
            location_seen=true;COPY(r->redirect,p);
        }
        s=line+2;
    }
    if(f->chunked&&f->content_len>=0)return false;
    f->scan=f->header;
    r->body=f->bytes+f->header;
    if(r->status>=300&&r->status<400&&r->redirect[0])return true;
    r->redirect[0]=0;
    r->download=attachment||!text;
    if(r->download&&(r->status<200||r->status>=300||r->status==206||ranged)){
        r->error="Sunucu eksiksiz bir dosya göndermedi.";return false;
    }
    /* Only a complete, identity-coded 200 response with a known length
     * may be streamed. Redirects and subresources never get a sink. */
    if(f->offer_limit&&r->download&&r->status==200&&!r->gzip&&f->content_len>HTTP_FILE){
        if((u32)f->content_len>f->offer_limit){
            r->error="Dosya için 512 MiB sınırı aşıldı.";return false;
        }
        r->streamed=true;r->length=f->content_len;r->body=NULL;
        return true;
    }
    if(f->content_len>f->capacity-f->header||f->content_len>(r->download?HTTP_FILE:HTTP_DOCUMENT)){
        r->error=r->download?"Dosya için 8 MiB veya bellek sınırı aşıldı.":"Bu sayfa 1 MiB sınırını aşıyor.";
        return false;
    }
    return true;
}
static ParseResult chunks(Frame *f,Response *r,bool final){
    char *buf=f->bytes;
    while(f->scan<f->used){
        int i=f->scan,n=0,digits=0;
        while(i<f->used){
            u8 c=buf[i];
            if(c>='0'&&c<='9')c-='0';
            else if(c>='A'&&c<='F')c=c-'A'+10;
            else if(c>='a'&&c<='f')c=c-'a'+10;
            else break;
            i++;
            if(++digits>8||(n=n*16+c)>REPLY_LIMIT)return RESP_INVALID;
        }
        if(!digits)return RESP_INVALID;
        if(i<f->used&&buf[i]==';'){
            while(i<f->used&&buf[i]!='\r'&&i-f->scan<1024)i++;
        }
        if(i+2>f->used)break;
        if(buf[i]!='\r'||buf[i+1]!='\n')return RESP_INVALID;
        i+=2;
        if(!n){
            /* End of chunks. Ignore optional trailer fields. */
            if(i+2>f->used)break;
            if(strncmp(buf+i,"\r\n",2)&&!strstr(buf+i,"\r\n\r\n"))break;
            r->length=f->decoded;
            r->body[r->length]=0;
            return RESP_DONE;
        }
        if(n+2>f->used-i)break;
        if(buf[i+n]!='\r'||buf[i+n+1]!='\n')return RESP_INVALID;
        memmove(r->body+f->decoded,buf+i,n);
        f->decoded+=n;
        f->scan=i+n+2;
    }
    return final?RESP_INVALID:RESP_MORE;
}
static ParseResult wire(Frame *f,Response *r,bool final){
    if(!f->capacity)f->capacity=REPLY_LIMIT;
    if(f->capacity<1||f->capacity>REPLY_LIMIT||f->used<0||f->used>f->capacity)return RESP_INVALID;
    f->bytes[f->used]=0;
    if(!f->header){
        int i=f->scan;
        for(;i+4<=f->used;i++){
            if(i+4>HEADER_LIMIT||!f->bytes[i])return RESP_INVALID;
            if(!strncmp(f->bytes+i,"\r\n\r\n",4)){f->header=i+4;break;}
        }
        if(!f->header){f->scan=i;return final?RESP_INVALID:RESP_MORE;}
        if(!parse_header(f,r))return RESP_INVALID;
        if(r->redirect[0]||r->status==204){
            r->length=0;r->body[0]=0;return RESP_DONE;
        }
    }
    if(f->chunked)return chunks(f,r,final);
    int n=f->used-f->header;
    if(r->streamed){
        if(n<0||r->received<0||r->received>r->length||n>r->length-r->received||
           (final&&n<r->length-r->received))return RESP_INVALID;
        if(!f->consume)return RESP_OFFER;
        if(n&&!f->consume((const u8*)f->bytes+f->header,n)){
            r->error="Dosya diske aktarılamadı. Depolama alanını kontrol et.";
            return RESP_INVALID;
        }
        r->received+=n;
        f->used=f->header;
        return r->received==r->length?RESP_DONE:RESP_MORE;
    }
    if(f->content_len>=0){
        if(n<f->content_len)return final?RESP_INVALID:RESP_MORE;
        n=f->content_len;
    }else if(!final)return RESP_MORE;
    r->length=n;
    r->body[n]=0;
    return RESP_DONE;
}

ParseResult parse_response(Frame *f,Response *r,bool final){
    ParseResult rc=wire(f,r,final);
    if(rc!=RESP_DONE||r->redirect[0]||r->status==204||r->streamed)return rc;
    int limit=r->download?HTTP_FILE:HTTP_DOCUMENT;
    if(!r->gzip){
        if(r->length<=limit)return RESP_DONE;
        r->error=r->download?"Dosya 8 MiB sınırını aşıyor.":"Bu sayfa 1 MiB sınırını aşıyor.";
        return RESP_INVALID;
    }
    /* The caller owns capacity+1 bytes. Move decompressed bytes to the
     * front, so no pointer outlives the frame that owns it. */
    limit=min(limit,f->capacity);
    u8 *clear=page_acquire(limit);
    if(!clear){r->error="Sıkıştırılmış veri için bellek yetersiz.";return RESP_INVALID;}
    u32 length;
    if(!gunzip((u8*)r->body,r->length,clear,limit,&length)){
        page_release(clear);
        r->error="Sıkıştırılmış veri bozuk veya boyut sınırı aşıldı.";
        return RESP_INVALID;
    }
    memcpy(f->bytes,clear,length);page_release(clear);
    f->bytes[length]=0;r->body=f->bytes;r->length=length;
    return RESP_DONE;
}
