/* Bounded document reader. Parsing is passive. A user action is required
 * before any linked image or same-origin search form can make a request. */
#include "reader.h"
#include "input.h"

static bool equal(const char *a,const char *end,const char *b){
    while(a!=end&&*b&&lower_ch((u8)*a)==(unsigned char)*b){a++;b++;}
    return a==end&&!*b;
}
static bool ws(char ch){return ch==' '||ch=='\t'||ch=='\n'||ch=='\r'||ch=='\f';}
static bool name_char(char c){
    return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_';
}
static u32 entity(const char **p){
    const char *s=*p+1,*q=s;
    while(*q&&*q!=';'&&q-s<=10)q++;
    if(*q!=';')return 0;
    u32 result=0;
    if(*s=='#'){
        s++;
        u32 n=0,base=10;
        if(*s=='X'||*s=='x'){s++;base=16;}
        while(s<q){
            u32 ch=lower_ch((u8)*s++);
            if(ch>='0'&&ch<='9')ch-='0';
            else if(base==16&&ch>='a'&&ch<='f')ch=ch-'a'+10;
            else return 0;
            n=n*base+ch;
            if(n>0x10ffff)return 0;
        }
        if(n>=32&&(n<0xd800||n>0xdfff))result=n;
    }else{
        static const struct {const char *name;u32 value;} map[]={
            {"amp",'&'},{"lt",'<'},{"gt",'>'},{"quot",'"'},{"apos",39},{"nbsp",32},
            {"mdash",8212},{"ndash",8211},{"hellip",8230},{"lsquo",8216},{"rsquo",8217},
            {"ldquo",8220},{"rdquo",8221},{"bull",8226},{"copy",169},{"reg",174}
        };
        for(int i=0;i<COUNT(map);i++)if(equal(s,q,map[i].name)){result=map[i].value;break;}
    }
    if(result)*p=q+1;
    return result;
}
/* Decode a bounded text range. Attribute references are decoded exactly
 * once, so an escaped ampersand cannot introduce a second attribute. */
static bool unescape(char *out,int cap,const char *p,const char *end,bool label){
    int n=0;
    bool gap=false;
    while(p<end){
        u32 ch=0;
        const char *q=p;
        if(*p=='&')ch=entity(&q);
        if(!ch||q>end){q=p;ch=utf8_next(&q);}
        if(q>end)break;
        p=q;
        if(label&&(ch<=32||ch==127)){gap=n!=0;continue;}
        if(!label&&(ch<32||ch==127))return false;
        char bytes[5];int size=utf8_write(bytes,ch);
        if(n+size+gap>=cap){if(!label)return false;break;}
        if(gap){out[n++]=' ';gap=false;}
        memcpy(out+n,bytes,size);n+=size;
    }
    out[n]=0;
    return n!=0;
}
enum { MISSING,EMPTY,TEXT_VALUE,INVALID };
static int read_attribute(const char *s,const char *end,const char *name,char *out,int cap,bool label){
    while(s<end){
        while(s<end&&(ws(*s)||*s=='/'))s++;
        const char *k=s;
        while(s<end&&!ws(*s)&&*s!='='&&*s!='/')s++;
        bool found=equal(k,s,name);
        while(s<end&&ws(*s))s++;
        if(s==end||*s!='='){
            if(found){if(out)*out=0;return EMPTY;}
            continue;
        }
        s++;
        while(s<end&&ws(*s))s++;
        if(s==end)return found?INVALID:MISSING;
        int quote=(*s=='"'||*s==39)?*s++:0;
        const char *start=s;
        while(s<end&&(quote?*s!=quote:!ws(*s)))s++;
        if(found){
            if(quote&&s==end)return INVALID;
            if(!out)return TEXT_VALUE;
            if(start==s){*out=0;return EMPTY;}
            return unescape(out,cap,start,s,label)?TEXT_VALUE:INVALID;
        }
        if(s<end)s++;
    }
    return MISSING;
}
static bool attribute(const char *s,const char *end,const char *name,char *out,int cap,bool label){
    return read_attribute(s,end,name,out,cap,label)==TEXT_VALUE;
}
static bool present(const char *s,const char *end,const char *name){
    return read_attribute(s,end,name,NULL,0,false)!=MISSING;
}
static int bookmark_url(Article *d,const Address *a){
    if(d->nlinks>=READER_LINKS)return 0;
    ++d->nlinks;
    COPY(d->links[d->nlinks],a->url);
    return d->nlinks;
}
static int add_link(Article *d,const Address *base,const char *s,const char *end){
    Address a;
    char href[URL_SIZE];
    if(!attribute(s,end,"href",href,sizeof href,false)||!resolve_url(&a,base,href))return 0;
    return bookmark_url(d,&a);
}
static bool tiny(const char *s,const char *end,const char *key){
    char val[16];
    return attribute(s,end,key,val,sizeof val,false)&&
           (!strcmp(val,"1")||!strcmp(val,"0")||!strcmp(val,"1px")||!strcmp(val,"0px"));
}
static bool image_tag(Article *d,const Address *base,const char *s,const char *end,int link){
    char source[URL_SIZE],alt[120];
    Address a;
    if(tiny(s,end,"width")||tiny(s,end,"height"))return false;
    bool named=attribute(s,end,"alt",alt,sizeof alt,true);
    int index=0;
    /* An img element is never a navigation. Only same-origin candidates
     * can be fetched, and only after a gesture for this particular page. */
    if(attribute(s,end,"src",source,sizeof source,false)&&resolve_url(&a,base,source)&&
       base->port==a.port&&base->secure==a.secure&&!strcmp(base->host,a.host)&&strcmp(a.url,base->url)){
        for(int i=1;i<=d->images;i++)if(!strcmp(d->source[i],a.url)){index=i;break;}
        if(!index&&d->images<READER_IMAGES){
            index=++d->images;
            COPY(d->source[index],a.url);
        }
        if(index&&!link)link=bookmark_url(d,&a);
    }
    if(!index&&!named)return false;
    if(!named)COPY(alt,"Görsel");
    int len=strlen(alt)+1;
    d->words[d->count++]=(Word){.offset=d->used,.space=3,.link=link,.picture=index};
    memcpy(d->text+d->used,alt,len);d->used+=len;
    return true;
}
static bool matches(const char *s,const char *value){return equal(s,s+strlen(s),value);}
static int add_field(Article *d,int form,int kind){
    if(d->fields==FIELD_LIMIT||d->count==READER_WORDS){
        d->form[form].valid=false;return 0;
    }
    int i=++d->fields;
    d->field[i]=(WebField){.form=form,.type=kind};
    if(kind!=FIELD_HIDDEN)d->words[d->count++]=(Word){.control=i,.space=2};
    return i;
}
static int begin_form(Article *d,const Address *base,const char *s,const char *end){
    int id=++d->forms;
    WebForm *f=d->form+id;
    *f=(WebForm){0};
    f->first=add_field(d,id,FIELD_NOTICE);
    if(!f->first)return id;
    char method[16]="",target[URL_SIZE]="";
    if(read_attribute(s,end,"method",method,sizeof method,false)==INVALID||
       (*method&&!matches(method,"get"))||
       read_attribute(s,end,"action",target,sizeof target,false)==INVALID)return id;
    Address url;
    if(!*target||*target=='#')url=*base;
    else if(!resolve_url(&url,base,target))return id;
    if(base->secure!=url.secure||base->port!=url.port||strcmp(url.host,base->host))return id;
    COPY(f->action,url.url);
    char *query=strchr(f->action,'?');
    if(query)*query=0;
    f->valid=true;
    return id;
}
static void field_text(char *out,int cap,const char *end){
    const char *text=end+1;
    while(*text&&*text!='<')text++;
    unescape(out,cap,end+1,text,true);
}
static int new_field(Article *d,int form,const char *s,const char *end,int kind){
    WebForm *f=d->form+form;
    if(!f->valid||present(s,end,"disabled"))return 0;
    if(present(s,end,"formaction")||present(s,end,"formmethod")||present(s,end,"form")){
        f->valid=false;return 0;
    }
    bool button=kind==FIELD_SUBMIT;
    if(kind!=FIELD_SELECT){
        char type[24]="";
        if(read_attribute(s,end,"type",type,sizeof type,false)==INVALID)f->valid=false;
        if(matches(type,"button")||matches(type,"reset"))return 0;
        if(button){
            if(*type&&!matches(type,"submit"))f->valid=false;
        }else if(matches(type,"submit"))kind=FIELD_SUBMIT;
        else if(matches(type,"checkbox"))kind=FIELD_CHECK;
        else if(matches(type,"radio"))kind=FIELD_RADIO;
        else if(matches(type,"hidden"))kind=FIELD_HIDDEN;
        else if(*type&&!matches(type,"text")&&!matches(type,"search"))f->valid=false;
        if(!f->valid)return 0;
    }
    int i=add_field(d,form,kind);
    if(!i)return 0;
    WebField *w=d->field+i;
    if(read_attribute(s,end,"name",w->name,sizeof w->name,false)==INVALID||
       (!*w->name&&kind!=FIELD_SUBMIT))f->valid=false;
    int value=read_attribute(s,end,"value",w->value,sizeof w->value,false);
    if(value==INVALID)f->valid=false;
    if(!attribute(s,end,"aria-label",w->label,sizeof w->label,true))
        attribute(s,end,"placeholder",w->label,sizeof w->label,true);
    w->required=present(s,end,"required");
    w->readonly=present(s,end,"readonly");
    if(kind==FIELD_SUBMIT){
        if(button&&!*w->label)field_text(w->label,sizeof w->label,end);
        if(!*w->label)COPY(w->label,*w->value?w->value:"Gönder");
        if(!f->submit)f->submit=i;
    }else if(kind==FIELD_CHECK||kind==FIELD_RADIO){
        if(value==MISSING)COPY(w->value,"on");
        w->checked=present(s,end,"checked");
        if(w->checked&&kind==FIELD_RADIO){
            for(int j=f->first;j<i;j++){
                WebField *other=d->field+j;
                if(other->type==FIELD_RADIO&&!strcmp(w->name,other->name))other->checked=false;
            }
        }
    }
    if(!*w->label)COPY(w->label,w->name);
    return i;
}
static void add_option(Article *d,int id,const char *s,const char *end){
    WebField *w=d->field+id;
    WebForm *f=d->form+w->form;
    if(!f->valid||present(s,end,"disabled"))return;
    if(d->choices==OPTION_LIMIT){f->valid=false;return;}
    int index=++d->choices;
    WebChoice *o=d->choice+index;
    *o=(WebChoice){0};
    field_text(o->label,sizeof o->label,end);
    switch(read_attribute(s,end,"value",o->value,sizeof o->value,false)){
        case INVALID:f->valid=false;break;
        case MISSING:COPY(o->value,o->label);break;
    }
    if(!*o->label)COPY(o->label,o->value);
    if(!w->options)w->start=index;
    if(present(s,end,"selected"))w->choice=w->options;
    w->options++;
}
static void end_form(Article *d,int id){
    WebForm *f=d->form+id;
    if(f->valid&&!f->submit){
        int i=add_field(d,id,FIELD_SUBMIT);
        if(i){f->submit=i;COPY(d->field[i].label,"Gönder");}
    }
    f->closed=true;
}

void read_article(Article *d,const Response *r){
    d->count=d->used=d->nlinks=d->images=d->forms=d->fields=d->choices=0;
    d->title[0]=0;
    d->shortened=false;
    const char *s=r->body,*hidden=NULL;
    int link=0,style=0,space=0,form=0,select=0,skipped=0;
    bool pre=!r->html,bold=false;
    while(*s){
        if(d->count==READER_WORDS||d->used>READER_TEXT-160){d->shortened=true;break;}
        if(r->html&&*s=='<'&&(s[1]=='/'||s[1]=='!'||s[1]=='?'||name_char(s[1]))){
            if(!strncmp(s,"<!--",4)){
                const char *after=strstr(s+4,"-->");
                if(!after)break;
                s=after+3;
                continue;
            }
            s++;
            bool close=*s=='/';
            if(close)s++;
            const char *tag=s;
            while(name_char(*s))s++;
            const char *end=s;
            int quote=0;
            while(*end){
                if(!quote&&*end=='>')break;
                if(quote&&*end==quote)quote=0;
                else if(!quote&&(*end==39||*end=='"'))quote=*end;
                end++;
            }
            if(!*end)break;
#define IS(name) equal(tag,s,name)
            if(hidden){
                if(close&&IS(hidden))hidden=NULL;
            }else if(!close&&(IS("script")||IS("style")||IS("title")||IS("svg")||IS("template"))){
                if(IS("title")&&!*d->title){
                    const char *text=end+1;
                    while(*text&&*text!='<')text++;
                    unescape(d->title,sizeof d->title,end+1,text,true);
                }
                hidden=IS("script")?"script":IS("style")?"style":IS("title")?"title":IS("svg")?"svg":"template";
            }else if(IS("form")){
                if(close){
                    if(skipped)skipped--;
                    else if(form){end_form(d,form);form=0;select=0;}
                }else if(form||skipped||d->forms==FORM_LIMIT){
                    if(form)d->form[form].valid=false;
                    skipped++;
                }else form=begin_form(d,&r->addr,s,end);
                space=3;link=0;
            }else if(form&&!skipped&&IS("select")){
                if(close){
                    if(select&&!d->field[select].options)d->form[form].valid=false;
                    select=0;
                }else{
                    if(select||present(s,end,"multiple"))d->form[form].valid=false;
                    select=new_field(d,form,s,end,FIELD_SELECT);
                }
                space=2;
            }else if(form&&!skipped&&select&&!close&&IS("option")){
                add_option(d,select,s,end);
            }else if(form&&!skipped&&!close&&(IS("input")||IS("button"))){
                new_field(d,form,s,end,IS("button")?FIELD_SUBMIT:FIELD_TEXT);
                if(IS("button"))hidden="button";
                space=2;
            }else if(form&&!skipped&&!close&&(IS("textarea")||IS("fieldset"))){
                if(IS("textarea"))hidden="textarea";
                if(IS("textarea")||present(s,end,"disabled"))d->form[form].valid=false;
            }else if(!close&&IS("img")){
                if(image_tag(d,&r->addr,s,end,link))space=3;
            }else if(IS("a")){
                link=close?0:add_link(d,&r->addr,s,end);
            }else if(IS("h1")||IS("h2")||IS("h3")||IS("h4")||IS("h5")||IS("h6")){
                style=close?0:IS("h1")?WORD_TITLE:WORD_SUBTITLE;space=3;
            }else if(IS("p")||IS("section")||IS("article")||IS("hr")||IS("blockquote")||IS("pre")){
                if(IS("pre"))pre=!close;
                space=3;
            }else if(IS("strong")||IS("b"))bold=!close;
            else if(IS("br")||IS("li")||IS("div")||IS("tr")||IS("header")||IS("footer")||IS("main"))
                space=max(space,2);
            else if(IS("td")||IS("th"))space=max(space,1);
#undef IS
            s=end+1;
            continue;
        }
        if(hidden||select){s++;continue;}
        if(ws(*s)){
            if(*s=='\n'&&pre)space=space>=2?3:2;
            else space=max(space,1);
            s++;
            continue;
        }
        int start=d->used,chars=0;
        while(*s&&!ws(*s)&&chars<32){
            if(*s=='<'&&r->html&&chars)break;
            u32 ch=(*s=='&'&&r->html)?entity(&s):0;
            if(!ch)ch=utf8_next(&s);
            if(ch<32||ch==127)continue;
            d->used+=utf8_write(d->text+d->used,ch);
            chars++;
        }
        if(!chars)continue;
        d->text[d->used++]=0;
        d->words[d->count++]=(Word){.offset=start,.link=link,.style=style?style:bold,.space=space};
        space=0;
    }
}
int article_text(const Article *d,char *out,int cap){
    int n=0;
    for(int i=0;i<d->count;i++){
        Word w=d->words[i];
        if(w.control)continue;
        const char *s=d->text+w.offset;
        int len=strlen(s);
        int gap=n&&w.space?(w.space==3?2:1):0;
        if(n+len+gap>=cap){if(cap>0)out[n]=0;return -1;}
        if(n&&w.space){
            out[n++]=w.space==1?' ':'\n';
            if(w.space==3)out[n++]='\n';
        }
        memcpy(out+n,s,len);n+=len;
    }
    if(cap>0)out[n]=0;
    return n;
}
