#include "http.h"
static bool letter(char c){return (c>='A'&&c<='Z')||(c>='a'&&c<='z');}
static bool digit(char c){return c>='0'&&c<='9';}
static bool scheme(const char *s,const char *low){
    for(;*low;low++,s++)if(*s!=*low&&!(letter(*s)&&*s+32==*low))return false;
    return true;
}
static bool valid_host(const char *s){
    int n=0;
    for(;*s;s++){
        if(*s=='.'){
            if(!n||s[-1]=='-')return false;
            n=0;
        }else if(letter(*s)||digit(*s)||(*s=='-'&&n)){
            if(++n>63)return false;
        }else return false;
    }
    return n&&s[-1]!='-';
}
bool parse_url(Address *out,const char *s){
    memset(out,0,sizeof(*out));
    if(scheme(s,"http://"))s+=7;
    else if(scheme(s,"https://")){s+=8;out->secure=true;}
    else out->secure=true;
    int n=0;
    while(*s&&!strchr("/:#?",*s)){
        if(n>=HOST_SIZE-1)return false;
        out->host[n++]=(*s>='A'&&*s<='Z')?*s+32:*s;
        s++;
    }
    if(!valid_host(out->host))return false;
    out->port=out->secure?443:80;
    COPY(out->authority,out->host);
    if(*s==':'){
        s++;
        int port=0;
        if(!digit(*s))return false;
        while(digit(*s)){
            port=port*10+(*s++-'0');
            if(port>65535)return false;
        }
        if(!port||(*s&&!strchr("/?#",*s)))return false;
        out->port=port;
        FMT(out->authority,"%s:%d",out->host,port);
    }
    static const char hex[]="0123456789ABCDEF";
    n=0;
    if(*s!='/')out->path[n++]='/';
    for(;*s&&*s!='#';s++){
        u8 ch=*s;
        if(ch<32||ch==127||ch=='\\')return false;
        if(ch>=128||ch==' '||ch=='"'||ch=='<'||ch=='>'){
            if(n+3>=URL_SIZE)return false;
            out->path[n++]='%';out->path[n++]=hex[ch>>4];out->path[n++]=hex[ch&15];
        }else{
            if(n>=URL_SIZE-1)return false;
            out->path[n++]=ch;
        }
    }
    if(strlen(out->path)+strlen(out->authority)+8>=URL_SIZE)return false;
    FMT(out->url,"%s://%s%s",out->secure?"https":"http",out->authority,out->path);
    return true;
}

bool resolve_url(Address *out,const Address *base,const char *s){
    if(!s[0]||s[0]=='#')return false;
    if(scheme(s,"http://")||scheme(s,"https://"))return parse_url(out,s);
    for(const char *q=s;*q&&!strchr("/?#",*q);q++)if(*q==':')return false;
    if(strlen(s)>=URL_SIZE)return false;
    char full[URL_SIZE*2+32];
    const char *proto=base->secure?"https":"http";
    if(*s=='/'&&s[1]=='/')FMT(full,"%s:%s",proto,s);
    else if(*s=='/')FMT(full,"%s://%s%s",proto,base->authority,s);
    else{
        char dir[URL_SIZE];COPY(dir,base->path);
        char *query=strchr(dir,'?');
        if(query)*query=0;
        if(*s!='?'){
            char *last=strrchr(dir,'/');
            if(!last)return false;
            last[1]=0;
            while(*s=='.'){
                if(!strncmp(s,"./",2))s+=2;
                else if(!strncmp(s,"../",3)){
                    s+=3;
                    if(dir[1]){
                        dir[strlen(dir)-1]=0;
                        strrchr(dir,'/')[1]=0;
                    }
                }else break;
            }
        }
        FMT(full,"%s://%s%s%s",proto,base->authority,dir,s);
    }
    return parse_url(out,full);
}
