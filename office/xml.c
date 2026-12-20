#include "xml.h"
#include "input.h"

static bool space(char c){return c==' '||c=='\t'||c=='\n'||c=='\r';}
static bool start(unsigned c){
    return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='_'||(c>=128&&c<=255);
}
static bool same(Slice a,Slice b){return a.n==b.n&&!memcmp(a.p,b.p,a.n);}
static bool named(Slice a,const char *s){
    for(int i=0;i<a.n;i++)if(a.p[i]==':'){a.p+=i+1;a.n-=i+1;break;}
    return a.n==(int)strlen(s)&&!memcmp(a.p,s,a.n);
}
static bool head(const Xml *x,const char *s){
    size_t n=strlen(s);return (size_t)(x->end-x->p)>=n&&!memcmp(x->p,s,n);
}
static void blank(Xml *x){while(x->p<x->end&&space(*x->p))x->p++;}
static bool identifier(Xml *x,Slice *a){
    if(x->p>=x->end||!start((u8)*x->p))return false;
    const char *p=x->p++;
    bool colon=false;
    while(x->p<x->end){
        u8 c=*x->p;
        if(c==':'){
            if(colon||x->p+1==x->end||!start((u8)x->p[1]))return false;
            colon=true;
        }else if(!start(c)&&c!='.'&&c!='-'&&(c<'0'||c>'9'))break;
        x->p++;
    }
    *a=(Slice){p,x->p-p};
    return a->n<=192;
}
static bool legal(u32 c){
    return c==9||c==10||c==13||(c>=32&&c<=0xd7ff)||(c>=0xe000&&c<=0xfffd)||(c>=0x10000&&c<=0x10ffff);
}
static int entity(Slice word){
    if(!word.n)return -1;
    if(word.p[0]!='#'){
        static const char *const names[]={"amp","quot","lt","gt","apos"};
        static const char values[]="&\"<>'";
        for(int i=0;i<COUNT(names);i++)if(same(word,(Slice){names[i],strlen(names[i])}))return values[i];
        return -1;
    }
    int n=0,pos=1,base=10;
    if(word.n>=2&&word.p[1]=='x'){base=16;pos++;}
    if(pos>=word.n)return -1;
    for(;pos<word.n;pos++){
        int c=(unsigned char)word.p[pos];
        if(c>='0'&&c<='9')c-='0';
        else if(base==16&&(c|32)>='a'&&(c|32)<='f')c=(c|32)-'a'+10;
        else return -1;
        n=n*base+c;
        if(n>0x10ffff)return -1;
    }
    return legal(n)?n:-1;
}
/* Return an exact length or -1, never silently truncate UTF-8. */
static int decode(Slice s,bool raw,char *out,int cap){
    int n=0;
    if(cap<1)return -1;
    out[0]=0;
    for(int i=0;i<s.n;){
        u8 c=s.p[i++];
        if(c=='&'&&!raw){
            int b=i;
            while(i<s.n&&i-b<=12&&s.p[i]!=';')i++;
            if(i==s.n||s.p[i]!=';')return -1;
            int code=entity((Slice){s.p+b,i-b});
            if(code<0)return -1;
            i++;
            char bytes[4];int k=utf8_write(bytes,code);
            if(n>=cap-k)return -1;
            memcpy(out+n,bytes,k);n+=k;
        }else{
            if(n>=cap-1)return -1;
            if(c=='\r'){if(i<s.n&&s.p[i]=='\n')i++;c='\n';}
            out[n++]=c;
        }
    }
    out[n]=0;return n;
}
static bool valid_bytes(const char *p,const char *end){
    while(p<end){
        u8 a=*p;
        if(a<128){if(!legal(a))return false;p++;continue;}
        int n=a>=240?4:a>=224?3:2;
        if(end-p<n)return false;
        const char *q=p;
        u32 c=utf8_next(&p);
        if(p-q!=n||!legal(c)||(c==0xfffd&&memcmp(q,"\xef\xbf\xbd",3)))return false;
    }
    return true;
}
void xml_begin(Xml *x,const char *data,u32 size){
    *x=(Xml){0};
    if(!data||!size||size>8u<<20||!valid_bytes(data,data+size)){x->kind=X_BAD;return;}
    x->p=data;x->end=data+size;
    if(head(x,"\xef\xbb\xbf"))x->p+=3;
}
static int scan(Xml *x){
    x->attrs=0;x->raw=false;x->text=(Slice){0};
    if(x->kind==X_BAD)return X_BAD;
    if(x->closing){x->closing=false;x->name=x->path[--x->depth];return X_END;}
    while(x->p<x->end){
        if(!x->depth){blank(x);if(x->p==x->end)break;}
        if(*x->p!='<'){
            if(!x->depth)return X_BAD;
            const char *p=x->p;
            while(x->p<x->end&&*x->p!='<')x->p++;
            x->text=(Slice){p,x->p-p};return X_TEXT;
        }
        if(head(x,"<!--")||head(x,"<?")){
            bool comment=x->p[1]=='!';
            const char *stop=comment?"-->":"?>";
            x->p+=comment?4:2;
            while(x->p<x->end&&!head(x,stop))x->p++;
            if(x->p==x->end)return X_BAD;
            x->p+=comment?3:2;continue;
        }
        if(head(x,"<![CDATA[")){
            if(!x->depth)return X_BAD;
            x->p+=9;const char *p=x->p;
            while(x->p<x->end&&!head(x,"]]>"))x->p++;
            if(x->p==x->end)return X_BAD;
            x->text=(Slice){p,x->p-p};x->p+=3;x->raw=true;return X_TEXT;
        }
        x->p++;
        if(x->p>=x->end)return X_BAD;
        if(*x->p=='/'){
            x->p++;
            if(!x->depth||!identifier(x,&x->name)||!same(x->name,x->path[--x->depth]))return X_BAD;
            blank(x);
            return x->p<x->end&&*x->p++=='>'?X_END:X_BAD;
        }
        if((!x->depth&&x->root)||x->depth==X_NEST||!identifier(x,&x->name))return X_BAD;
        x->path[x->depth++]=x->name;
        x->root=true;
        for(;;){
            const char *before=x->p;blank(x);
            if(x->p==x->end)return X_BAD;
            if(*x->p=='>'){x->p++;return X_BEGIN;}
            if(head(x,"/>")){x->p+=2;x->closing=true;return X_BEGIN;}
            int n=x->attrs;
            if(before==x->p||n>=X_ATTR||!identifier(x,x->key+n))return X_BAD;
            for(int i=0;i<n;i++)if(same(x->key[i],x->key[n]))return X_BAD;
            blank(x);
            if(x->p==x->end||*x->p++!='=')return X_BAD;
            blank(x);
            if(x->p==x->end||(*x->p!='\''&&*x->p!='"'))return X_BAD;
            char delimiter=*x->p++;
            const char *p=x->p;
            while(x->p<x->end&&*x->p!=delimiter)if(*x->p++=='<')return X_BAD;
            if(x->p==x->end)return X_BAD;
            x->value[x->attrs++]=(Slice){p,x->p-p};x->p++;
        }
    }
    return x->depth||!x->root?X_BAD:X_EOF;
}
int xml_next(Xml *x){return x->kind=scan(x);}
bool xml_named(const Xml *x,const char *key){
    return (x->kind==X_BEGIN||x->kind==X_END)&&named(x->name,key);
}
bool xml_under(const Xml *x,const char *key){
    for(int i=x->depth-1;i>=0;i--)if(named(x->path[i],key))return true;
    return false;
}
int xml_text(const Xml *x,char *dst,int cap){
    if(x->kind!=X_TEXT)return -1;
    return decode(x->text,x->raw,dst,cap);
}
int xml_attr(const Xml *x,const char *key,char *dst,int cap){
    if(cap<=0)return -1;
    dst[0]=0;
    for(int i=0;i<x->attrs;i++)if(named(x->key[i],key))
        return decode(x->value[i],false,dst,cap);
    return 0;
}
int xml_number(const char *s,int def){
    if(!*s)return def;
    int n=0;
    for(;*s;s++){
        if(*s<'0'||*s>'9'||n>100000000)return def;
        n=n*10+*s-'0';
    }
    return n;
}
int xml_int(const Xml *x,const char *key,int def){
    char val[20];
    return xml_attr(x,key,val,sizeof val)>0?xml_number(val,def):def;
}
bool xml_is(const Xml *x,const char *key,const char *value){
    char val[128];return xml_attr(x,key,val,sizeof val)>0&&!strcmp(val,value);
}
