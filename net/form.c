/* A form is a draft GET URL. Nothing in this file can perform network I/O.
 * Reject the entire draft if any field is unsupported or cannot fit. */
#include "reader.h"

bool web_field_active(const Article *d,int index){
    if(!d||index<1||index>d->fields)return false;
    const WebField *w=d->field+index;
    if(!w->form||w->form>d->forms||w->type==FIELD_NOTICE||w->type==FIELD_HIDDEN)return false;
    const WebForm *f=d->form+w->form;
    return f->valid&&f->closed&&f->submit;
}
void web_field_toggle(Article *d,int index,int direction){
    if(!web_field_active(d,index))return;
    WebField *w=d->field+index;
    if(w->type==FIELD_CHECK)w->checked=!w->checked;
    if(w->type==FIELD_RADIO){
        for(int i=1;i<=d->fields;i++){
            WebField *q=d->field+i;
            if(q->form==w->form&&q->type==FIELD_RADIO&&!strcmp(w->name,q->name))q->checked=i==index;
        }
    }
    if(w->type==FIELD_SELECT&&w->options){
        w->choice=(w->choice+w->options+(direction<0?-1:1))%w->options;
    }
}
static bool encode(char *url,int *pos,const char *s){
    static const char hex[]="0123456789ABCDEF";
    int p=*pos;
    for(;*s;s++){
        u8 ch=*s;
        if(ch<32||ch==127||p>=URL_SIZE-1)return false;
        if(ch==' ')url[p++]='+';
        else if((ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||
                (ch>='0'&&ch<='9')||ch=='-'||ch=='_'||ch=='.'||ch=='*')url[p++]=ch;
        else{
            if(p>=URL_SIZE-3)return false;
            url[p++]='%';url[p++]=hex[ch>>4];url[p++]=hex[ch&15];
        }
    }
    url[p]=0;*pos=p;return true;
}
int web_form_request(const Article *d,const Address *base,int index,char out[URL_SIZE],int *missing){
    *out=0;*missing=0;
    if(!base||!web_field_active(d,index))return FORM_BLOCKED;
    const WebField *control=d->field+index;
    const WebForm *f=d->form+control->form;
    int submit=control->type==FIELD_SUBMIT?index:f->submit;
    Address target;
    if(!parse_url(&target,f->action)||base->secure!=target.secure||
       base->port!=target.port||strcmp(base->host,target.host))return FORM_BLOCKED;
    char request[URL_SIZE];COPY(request,target.url);
    int p=strlen(request);
    bool first=true;
    for(int i=1;i<=d->fields;i++){
        const WebField *w=d->field+i;
        if(w->form!=control->form||!w->name[0]||w->type==FIELD_NOTICE)continue;
        if(w->type==FIELD_SUBMIT&&i!=submit)continue;
        const char *value=w->value;
        if(w->type==FIELD_SELECT){
            if(!w->options||w->choice>=w->options||w->start+w->choice>d->choices)return FORM_BLOCKED;
            value=d->choice[w->start+w->choice].value;
        }
        if((w->type==FIELD_CHECK||w->type==FIELD_RADIO)&&!w->checked){
            if(!w->required)continue;
            bool found=false;
            if(w->type==FIELD_RADIO)for(int j=1;j<=d->fields;j++){
                const WebField *q=d->field+j;
                if(q->form==w->form&&q->type==FIELD_RADIO&&!strcmp(q->name,w->name)&&q->checked)found=true;
            }
            if(found)continue;
            *missing=i;return FORM_REQUIRED;
        }
        if(w->required&&!*value&&(w->type==FIELD_TEXT||w->type==FIELD_SELECT)){
            *missing=i;return FORM_REQUIRED;
        }
        if(p>=URL_SIZE-1)return FORM_LENGTH;
        request[p++]=first?'?':'&';first=false;
        if(!encode(request,&p,w->name)||p>=URL_SIZE-1)return FORM_LENGTH;
        request[p++]='=';
        if(!encode(request,&p,value))return FORM_LENGTH;
    }
    if(!parse_url(&target,request))return FORM_LENGTH;
    memcpy(out,target.url,strlen(target.url)+1);
    return FORM_OK;
}
