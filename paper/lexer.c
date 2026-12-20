/* Length-delimited PDF tokens. Strings and streams may contain zeroes.
 * A reference is recognized only in object syntax, never inside a page's
 * graphics program. Arrays and dictionaries are kept as source slices. */
#include "inside.h"
void pdf_skip(Scan *s){
    while(s->p!=s->end){
        if(ws(*s->p)){s->p++;continue;}
        if(*s->p!='%')break;
        while(s->p!=s->end&&*s->p!='\r'&&*s->p!='\n')s->p++;
    }
}
static bool natural(Scan *s,int *out){
    int n=0;
    if(s->p==s->end||!digit(*s->p))return false;
    while(s->p!=s->end&&digit(*s->p)){
        if(n>100000000)return false;
        n=n*10+*s->p++-'0';
    }
    if(s->p!=s->end&&!delim(*s->p))return false;
    *out=n;return true;
}
int pdf_ref_id(Token t){
    int id;Scan s=view(t);
    return t.kind==PDF_REF&&natural(&s,&id)?id:-1;
}
static bool ref_after(Scan *s){
    Scan q=*s;
    pdf_skip(&q);
    int gen;
    if(!natural(&q,&gen)||gen>65535)return false;
    pdf_skip(&q);
    if(q.p==q.end||*q.p!='R'||(q.p+1<q.end&&!delim(q.p[1])))return false;
    s->p=q.p+1;return true;
}
static Token item(Book *b,Scan *s,bool refs,int depth){
    if(!spend(b,4))return (Token){0};
    const u8 *old=s->p;
    pdf_skip(s);
    if(s->p==s->end)return (Token){0};
    const u8 *start=s->p;
    int c=*s->p++,type=PDF_WORD;
    if(c=='['||(c=='<'&&s->p<s->end&&*s->p=='<')){
        if(depth>=PDF_DEPTH){b->error=PAPER_LIMIT;goto bad;}
        bool dict=c=='<';
        if(dict)s->p++;
        type=dict?PDF_DICT:PDF_ARRAY;
        while(true){
            pdf_skip(s);
            if(s->p==s->end)goto bad;
            if(!dict&&*s->p==']'){s->p++;break;}
            if(dict&&s->end-s->p>=2&&s->p[0]=='>'&&s->p[1]=='>'){s->p+=2;break;}
            Token token=item(b,s,refs,depth+1);
            if(!token.kind)goto bad;
            if(dict&&(token.kind!=PDF_NAME||!item(b,s,refs,depth+1).kind))goto bad;
        }
    }else if(c=='('){
        type=PDF_STRING;int nesting=1;
        while(s->p<s->end&&nesting){
            int a=*s->p++;
            if(a=='\\'&&s->p!=s->end)s->p++;
            else if(a=='(')nesting++;
            else if(a==')')nesting--;
        }
        if(nesting)goto bad;
    }else if(c=='<'){
        type=PDF_HEX;
        while(s->p!=s->end&&*s->p!='>')s->p++;
        if(s->p==s->end)goto bad;
        s->p++;
    }else if(c=='/'){
        type=PDF_NAME;start++;
        while(s->p!=s->end&&!delim(*s->p))s->p++;
    }else if(delim(c))goto bad;
    else{
        while(s->p!=s->end&&!delim(*s->p))s->p++;
        if(digit(c)||c=='+'||c=='-'||c=='.'){
            type=PDF_NUMBER;
            if(refs&&digit(c)&&s->p-start<=10){
                bool possible=true;
                for(const u8 *z=start+1;z<s->p;z++)if(!digit(*z))possible=false;
                if(possible&&ref_after(s))type=PDF_REF;
            }
        }
    }
    if(!spend(b,s->p-old))goto bad;
    return (Token){start,s->p-start,type};
bad:
    s->p=s->end;if(!b->error)b->error=PAPER_FORMAT;
    return (Token){0};
}
Token pdf_read(Book *b,Scan *s,bool refs){return item(b,s,refs,0);}
Token pdf_named(Book *b,Token dict,Token key){
    if(dict.kind!=PDF_DICT||key.kind!=PDF_NAME)return (Token){0};
    Scan s=members(dict);
    while(s.p!=s.end){
        Token tag=pdf_read(b,&s,true);
        if(tag.kind!=PDF_NAME)break;
        Token value=pdf_read(b,&s,true);
        if(same(tag,key))return value;
        if(!value.kind)break;
    }
    return (Token){0};
}
Token pdf_find(Book *b,Token dict,const char *key){
    return pdf_named(b,dict,(Token){(const u8*)key,strlen(key),PDF_NAME});
}
Token pdf_get(Book *b,Token dict,const char *key){
    return pdf_resolve(b,pdf_find(b,dict,key));
}
int number(Token t,int def){
    if(t.kind!=PDF_NUMBER||!t.n||t.n>14)return def;
    Scan q=view(t);bool neg=*q.p=='-';
    if(neg||*q.p=='+')q.p++;
    int value;
    if(!natural(&q,&value)||q.p!=q.end)return def;
    return neg?-value:value;
}
double real(Token t,double def){
    if(t.kind!=PDF_NUMBER||!t.n||t.n>48)return def;
    Scan s=view(t);bool neg=*s.p=='-',any=false;
    if(neg||*s.p=='+')s.p++;
    double v=0;
    while(s.p!=s.end&&digit(*s.p)){
        any=true;v=v*10+(*s.p++-'0');
        if(v>1.e8)return def;
    }
    if(s.p!=s.end&&*s.p=='.'){
        s.p++;double w=.1;
        while(s.p!=s.end&&digit(*s.p)){
            any=true;v+=(*s.p++-'0')*w;w*=.1;
        }
    }
    return (any&&s.p==s.end)?(neg?-v:v):def;
}
int pdf_integer(Book *b,Token dict,const char *key,int def){
    return number(pdf_get(b,dict,key),def);
}
bool pdf_numbers(Book *b,Token v,double *a,int count){
    if(v.kind!=PDF_ARRAY)return false;
    Scan s=members(v);
    for(int i=0;i<count;i++){
        Token t=pdf_resolve(b,pdf_read(b,&s,true));
        if(t.kind!=PDF_NUMBER)return false;
        a[i]=real(t,0);
    }
    return true;
}
int pdf_string(Token t,u8 *out,u32 cap){
    if(!is_string(t)||t.n<2)return -1;
    u32 n=0;int half=-1;
    const u8 *p=t.p+1,*end=t.p+t.n-1;
    while(p<end){
        int c=*p++;
        if(t.kind==PDF_HEX){
            if(ws(c))continue;
            int h=nibble(c);if(h<0)return -1;
            if(half<0){half=h;continue;}
            c=half*16+h;half=-1;
        }else if(c=='\\'){
            if(p==end)return -1;
            c=*p++;
            if(c=='n')c='\n';else if(c=='r')c='\r';else if(c=='t')c='\t';
            else if(c=='b')c='\b';else if(c=='f')c='\f';
            else if(c=='\r'||c=='\n'){
                if(c=='\r'&&p<end&&*p=='\n')p++;
                continue;
            }else if(c>='0'&&c<='7'){
                c-='0';
                for(int i=0;i<2&&p<end&&*p>='0'&&*p<='7';i++)c=c*8+*p++-'0';
            }
        }else if(c=='\r'){
            c='\n';if(p<end&&*p=='\n')p++;
        }
        if(n>=cap)return -1;
        out[n++]=c;
    }
    if(half>=0){if(n>=cap)return -1;out[n++]=half*16;}
    return n;
}
