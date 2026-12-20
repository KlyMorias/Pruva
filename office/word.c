/* Import the logical text, not cached layout or embedded objects. Keep
 * all conversion in an independent result. The original ZIP is immutable. */
#include "inside.h"
enum { NUMBERING=192 };
typedef struct {
    char id[88],parent[88];
    u16 run,mask;
    u8 para,fields;
    bool hidden;
} Style;
typedef struct {
    Style styles[OFFICE_STYLE_LIMIT];
    bool styles_lost;
    int count;
    u8 list[NUMBERING],abstract[NUMBERING];
    char text[RICH_CAP];
    int start;
    bool paragraphs,force_break;
    RichText *doc;
} Word;
static Style *style_named(Word *w,const char *id){
    if(*id)for(int k=w->count-1;k>=0;k--)if(!strcmp(w->styles[k].id,id))return w->styles+k;
    return NULL;
}
static void run(Style *s,int mask,int value){
    s->mask|=mask;s->run=(s->run&~mask)|(value&mask);
}
static void para(Style *s,int mask,int value){
    s->fields|=mask;s->para=(s->para&~mask)|(value&mask);
}
static void overlay(Style *out,const Style *s){
    para(out,s->fields,s->para);run(out,s->mask,s->run);out->hidden|=s->hidden;
}
static void identify(Style *s,const char *id){
    if(!strcmp(id,"Title")||!strcmp(id,"title"))para(s,P_STYLE,P_TITLE);
    else if(!strcmp(id,"Heading1")||!strcmp(id,"Heading 1")||!strcmp(id,"heading 1")||
            !strcmp(id,"Heading_20_1"))para(s,P_STYLE,P_HEAD);
    else if(!strncmp(id,"Heading",7)||!strncmp(id,"heading",7))para(s,P_STYLE,P_SUBHEAD);
    else if(!strcmp(id,"Quote")||!strcmp(id,"Quotations"))para(s,P_STYLE,P_QUOTE);
    else if(!strcmp(id,"ListBullet"))para(s,P_LIST,P_BULLET);
    else if(!strcmp(id,"ListNumber"))para(s,P_LIST,P_NUMBER);
    else if(!strcmp(id,"Strong"))run(s,R_BOLD,R_BOLD);
    else if(!strcmp(id,"Emphasis"))run(s,R_ITALIC,R_ITALIC);
}
static void apply(Word *w,Style *s,const char *id){
    Style *chain[12],*p=style_named(w,id);
    int n=0;
    while(p&&n<COUNT(chain)){
        chain[n++]=p;p=style_named(w,p->parent);
    }
    while(n)overlay(s,chain[--n]);
    identify(s,id);
}
/* A paragraph style supplies its own emphasis. Only preserve an
 * explicit run override when a writer later changes that paragraph
 * back to body text. Called before processing the first inline span. */
static void implicit_style(Style *s){
    int cls=s->para&P_STYLE;
    int mask=cls==P_QUOTE?R_ITALIC:cls?R_BOLD:0;
    s->mask&=~mask;s->run&=~mask;
}
static int rgb(const char *p){
    if(*p=='#')p++;
    if(strlen(p)!=6)return -1;
    int value=0;
    for(;*p;p++){
        int n=(u8)*p;
        if(n>='0'&&n<='9')n-='0';
        else if((n|32)>='a'&&(n|32)<='f')n=(n|32)-'a'+10;
        else return -1;
        value=16*value+n;
    }
    return value;
}
static void align_text(Style *s,const char *v){
    para(s,P_ALIGN,!strcmp(v,"center")?P_CENTER:!strcmp(v,"right")||!strcmp(v,"end")?P_RIGHT:0);
}
static void word_format(Word *w,Style *s,const Xml *x,bool definitions){
    char v[96]={0};if(xml_attr(x,"val",v,sizeof v)<0)return;
    bool on=strcmp(v,"0")&&strcmp(v,"none")&&strcmp(v,"false")&&strcmp(v,"off");
    if(xml_named(x,"pStyle")||xml_named(x,"rStyle"))apply(w,s,v);
    else if(xml_named(x,"b"))run(s,R_BOLD,on?R_BOLD:0);
    else if(xml_named(x,"i"))run(s,R_ITALIC,on?R_ITALIC:0);
    else if(xml_named(x,"u"))run(s,R_UNDERLINE,on?R_UNDERLINE:0);
    else if(xml_named(x,"strike"))run(s,R_STRIKE,on?R_STRIKE:0);
    else if(xml_named(x,"highlight"))run(s,R_MARK,on?R_MARK:0);
    else if(xml_named(x,"vanish"))s->hidden=on;
    else if(xml_named(x,"rFonts")&&(xml_is(x,"ascii","Consolas")||xml_is(x,"ascii","Courier New")))run(s,R_CODE,R_CODE);
    else if(xml_named(x,"sz")&&!definitions)run(s,R_SIZE,rich_point(xml_number(v,0)/2));
    else if(xml_named(x,"color")){
        int tone=rgb(v);
        if(tone>=0&&!definitions)run(s,R_FG,rich_tone(tone));
    }else if(xml_named(x,"jc"))align_text(s,v);
    else if(xml_named(x,"pageBreakBefore"))para(s,P_BREAK,on?P_BREAK:0);
    else if(xml_named(x,"numId")){
        int id=xml_number(v,0);
        if(id>0&&id<NUMBERING&&w->list[id])para(s,P_LIST,w->list[id]);
        else para(s,P_LIST,id?P_BULLET:0);
    }
}
static void odf_format(Style *s,Xml *x){
    char v[80];
    if(xml_attr(x,"font-weight",v,sizeof v)>0)run(s,R_BOLD,!strcmp(v,"bold")?R_BOLD:0);
    if(xml_attr(x,"font-style",v,sizeof v)>0)run(s,R_ITALIC,!strcmp(v,"italic")?R_ITALIC:0);
    if(xml_attr(x,"text-underline-style",v,sizeof v)>0)run(s,R_UNDERLINE,strcmp(v,"none")?R_UNDERLINE:0);
    if(xml_attr(x,"text-line-through-style",v,sizeof v)>0)run(s,R_STRIKE,strcmp(v,"none")?R_STRIKE:0);
    if(xml_attr(x,"font-name",v,sizeof v)>0&&!strcmp(v,"Courier New"))run(s,R_CODE,R_CODE);
    if(xml_attr(x,"font-size",v,sizeof v)>0&&name_suffix(v,"pt")){
        v[strlen(v)-2]=0;char *dot=strchr(v,'.');if(dot)*dot=0;
        int n=xml_number(v,0);if(n)run(s,R_SIZE,rich_point(n));
    }
    if(xml_attr(x,"background-color",v,sizeof v)>0&&rgb(v)>=0)run(s,R_MARK,R_MARK);
    if(xml_attr(x,"color",v,sizeof v)>0&&rgb(v)>=0)run(s,R_FG,rich_tone(rgb(v)));
    if(xml_attr(x,"text-align",v,sizeof v)>0)align_text(s,v);
    if(xml_is(x,"break-before","page"))para(s,P_BREAK,P_BREAK);
}
static void definition(Word *w,Xml *x,bool odt,Style **current){
    if(xml_named(x,"style")||(odt&&xml_named(x,"list-style"))){
        *current=NULL;
        if(x->kind!=X_BEGIN)return;
        if(w->count>=OFFICE_STYLE_LIMIT){w->styles_lost=true;return;}
        Style *s=w->styles+w->count;
        if(xml_attr(x,odt?"name":"styleId",s->id,sizeof s->id)<=0)return;
        if(odt&&xml_attr(x,"parent-style-name",s->parent,sizeof s->parent)<0)s->parent[0]=0;
        identify(s,s->parent);
        identify(s,s->id);
        *current=s;w->count++;return;
    }
    Style *s=*current;
    if(!s||x->kind!=X_BEGIN)return;
    if(odt){
        if(xml_named(x,"text-properties")||xml_named(x,"paragraph-properties"))odf_format(s,x);
        else if(xml_named(x,"list-level-style-number")&&xml_int(x,"level",1)==1)para(s,P_LIST,P_NUMBER);
        else if(xml_named(x,"list-level-style-bullet")&&xml_int(x,"level",1)==1)para(s,P_LIST,P_BULLET);
        /* A named paragraph's default font size belongs to its style,
         * not to every individual character. Preserve explicit spans. */
        static const int size[]={11,26,20,16,12};
        if(*s->parent&&(s->run&R_SIZE)==rich_point(size[s->para&P_STYLE])){
            s->mask&=~R_SIZE;s->run&=~R_SIZE;
        }
    }else if(xml_named(x,"basedOn")){
        if(xml_attr(x,"val",s->parent,sizeof s->parent)<0)s->parent[0]=0;
    }else if(xml_named(x,"name")){
        char v[80];
        if(xml_attr(x,"val",v,sizeof v)>0)identify(s,v);
    }else word_format(w,s,x,true);
}
static int styles(Reader *r,Word *w,bool odt){
    int status=open_part(r,odt?"styles.xml":"word/styles.xml",true);
    if(status==OFFICE_UNSUPPORTED)return OFFICE_OK;
    if(status)return status;
    Style *style=NULL;Xml *x=&r->xml;
    while(xml_next(x)>0)definition(w,x,odt,&style);
    return x->kind==X_EOF?OFFICE_OK:OFFICE_INVALID;
}
static int numbering(Reader *r,Word *w){
    int status=open_part(r,"word/numbering.xml",true);
    if(status==OFFICE_UNSUPPORTED)return OFFICE_OK;
    if(status)return status;
    Xml *x=&r->xml;int a=-1,id=-1,level=-1;
    while(xml_next(x)>0){
        if(xml_named(x,"abstractNum"))a=xml_int(x,"abstractNumId",-1);
        else if(xml_named(x,"num"))id=xml_int(x,"numId",-1);
        else if(xml_named(x,"lvl"))level=xml_int(x,"ilvl",-1);
        if(x->kind!=X_BEGIN)continue;
        if(xml_named(x,"numFmt")&&level==0&&a>=0&&a<NUMBERING)
            w->abstract[a]=xml_is(x,"val","bullet")?P_BULLET:P_NUMBER;
        if(xml_named(x,"abstractNumId")&&id>0&&id<NUMBERING){
            int n=xml_int(x,"val",-1);
            if(n>=0&&n<NUMBERING)w->list[id]=w->abstract[n];
        }
    }
    return x->kind==X_EOF?OFFICE_OK:OFFICE_INVALID;
}
static bool paragraph(Word *w,bool same_row){
    RichText *d=w->doc;
    if(w->paragraphs&&!rich_append(d,same_row?"\t":"\n",1,0,d->para[d->length]))return false;
    w->paragraphs=true;
    if(!same_row)w->start=d->length;
    return true;
}
static bool append(Word *w,Style *s,const char *p,int n){
    if(s->hidden)return true;
    return rich_append(w->doc,p,n,s->run,s->para);
}
static void finish(Word *w,const Style *s){
    RichText *d=w->doc;
    memset(d->para+w->start,s->para,d->length-w->start+1);
    d->run[d->length]=s->run;
}
static int add_text(Word *w,Style *style,Xml *x){
    int n=xml_text(x,w->text,sizeof w->text);
    if(n<0)return OFFICE_INVALID;
    for(int i=0;i<n;i++)if(w->text[i]=='\n'||w->text[i]=='\r')w->text[i]=' ';
    return append(w,style,w->text,n)?OFFICE_OK:OFFICE_LIMIT;
}
static int read_word(Reader *r,Word *w){
    int code=open_part(r,"word/document.xml",false);if(code)return code;
    Xml *x=&r->xml;
    Style ps={0},cs={0};
    int body=0,p=0,skip=0,text=0,span=0,cell=0,row=0;
    bool seen=false,joined=false;
    int *warnings=&r->output->flags;
    while(xml_next(x)>0){
        if(skip){if(x->depth<skip)skip=0;continue;}
        if(x->kind==X_TEXT){
            if(text){
                code=add_text(w,&cs,x);if(code)return code;
            }
            continue;
        }
        if(x->kind==X_END){
            if(text>x->depth)text=0;
            if(span>x->depth)span=0;
            if(p>x->depth){finish(w,&ps);p=0;}
            if(body>x->depth)body=0;
            if(row>x->depth){cell=row=0;joined=false;}
            continue;
        }
        if(x->depth==1&&!xml_named(x,"document"))return OFFICE_INVALID;
        if(xml_named(x,"body")&&x->depth==2){body=x->depth;seen=true;continue;}
        if(!body)continue;
        if(xml_named(x,"drawing")||xml_named(x,"pict")||xml_named(x,"object")||xml_named(x,"AlternateContent")){
            *warnings|=OFFICE_PICTURES;skip=x->depth;continue;
        }
        if(xml_named(x,"del")||xml_named(x,"moveFrom")||xml_named(x,"pPrChange")||xml_named(x,"rPrChange")){
            skip=x->depth;continue;
        }
        if(xml_named(x,"instrText")||xml_named(x,"fldSimple")||xml_named(x,"hyperlink")||
           xml_named(x,"footnoteReference")||xml_named(x,"headerReference")||xml_named(x,"footerReference"))*warnings|=OFFICE_FIELDS;
        if(xml_named(x,"tbl"))*warnings|=OFFICE_TABLES;
        if(xml_named(x,"tr")){row=x->depth;cell=0;joined=false;}
        if(xml_named(x,"tc")&&row){joined=cell>0;cell++;}
        if(xml_named(x,"p")){
            if(p)return OFFICE_INVALID;
            if(!paragraph(w,joined))return OFFICE_LIMIT;
            joined=false;p=x->depth;ps=(Style){0};
            if(w->force_break){para(&ps,P_BREAK,P_BREAK);w->force_break=false;}
            continue;
        }
        if(!p)continue;
        if(xml_named(x,"r")){cs=ps;implicit_style(&cs);span=x->depth;continue;}
        if(span){
            if(xml_named(x,"t")){text=x->depth;continue;}
            if(xml_named(x,"br")||xml_named(x,"cr")){
                if(xml_is(x,"type","page")){
                    if(!paragraph(w,false))return OFFICE_LIMIT;
                    para(&ps,P_BREAK,P_BREAK);
                }else if(!append(w,&cs,"\v",1))return OFFICE_LIMIT;
            }else if(xml_named(x,"tab")){
                if(!append(w,&cs,"\t",1))return OFFICE_LIMIT;
            }else if(xml_named(x,"noBreakHyphen")){
                if(!append(w,&cs,"-",1))return OFFICE_LIMIT;
            }else if(xml_under(x,"rPr"))word_format(w,&cs,x,false);
        }else if(xml_under(x,"pPr")&&!xml_under(x,"rPr"))word_format(w,&ps,x,false);
    }
    return seen&&x->kind==X_EOF?OFFICE_OK:OFFICE_INVALID;
}
static int read_odt(Reader *r,Word *w){
    int code=open_part(r,"content.xml",false);if(code)return code;
    Xml *x=&r->xml;Style *def=NULL;
    Style prior[X_NEST+1]={0},current={0},block={0};
    int skip=0,p=0,body=0,list=0,row=0,cell=0;
    bool seen=false,joined=false;
    int *warnings=&r->output->flags;
    while(xml_next(x)>0){
        if(skip){if(x->depth<skip)skip=0;continue;}
        if(!body){
            if(x->kind==X_BEGIN&&xml_named(x,"text")&&xml_under(x,"body")){
                body=x->depth;seen=true;
            }else definition(w,x,true,&def);
            continue;
        }
        if(x->kind==X_END){
            if(p>x->depth){finish(w,&block);p=0;}
            if(row>x->depth){cell=row=0;joined=false;}
            if(body>x->depth)body=0;
            if(xml_named(x,"list")&&list)list--;
            current=prior[x->depth+1];
            continue;
        }
        if(x->kind==X_TEXT){
            if(p){code=add_text(w,&current,x);if(code)return code;}
            continue;
        }
        prior[x->depth]=current;
        if(xml_named(x,"frame")||xml_named(x,"image")||xml_named(x,"object")){
            *warnings|=OFFICE_PICTURES;skip=x->depth;continue;
        }
        if(xml_named(x,"annotation")||xml_named(x,"note")||xml_named(x,"tracked-changes")){
            *warnings|=OFFICE_FIELDS;skip=x->depth;continue;
        }
        if(xml_named(x,"table"))*warnings|=OFFICE_TABLES;
        if(xml_named(x,"table-row")){row=x->depth;cell=0;joined=false;}
        if(xml_named(x,"table-cell")&&row){joined=cell>0;cell++;}
        bool start=xml_named(x,"p")||xml_named(x,"h");
        if(start||xml_named(x,"span")||xml_named(x,"list")){
            char id[88];
            if(xml_named(x,"list")){list++;para(&current,P_LIST,P_BULLET);}
            if(xml_attr(x,"style-name",id,sizeof id)>0)apply(w,&current,id);
        }
        if(start){
            if(p)return OFFICE_INVALID;
            if(!paragraph(w,joined))return OFFICE_LIMIT;
            p=x->depth;joined=false;
            if(xml_named(x,"h")&&!(current.para&P_STYLE))
                para(&current,P_STYLE,xml_int(x,"outline-level",1)==1?P_HEAD:P_SUBHEAD);
            implicit_style(&current);block=current;continue;
        }
        if(!p)continue;
        if(xml_named(x,"s")){
            int n=xml_int(x,"c",1);if(n<1||n>=RICH_CAP)return OFFICE_LIMIT;
            memset(w->text,' ',n);if(!append(w,&current,w->text,n))return OFFICE_LIMIT;
        }else if(xml_named(x,"tab")||xml_named(x,"line-break")){
            if(!append(w,&current,xml_named(x,"tab")?"\t":"\v",1))return OFFICE_LIMIT;
        }
    }
    return seen&&x->kind==X_EOF?OFFICE_OK:OFFICE_INVALID;
}
int office_word(Reader *r,bool odt){
    Word *w=allocate_part(r,sizeof *w);
    if(!w)return OFFICE_NO_MEMORY;
    w->doc=&r->output->rich;
    int status=odt?OFFICE_OK:numbering(r,w);
    if(!status)status=styles(r,w,odt);
    if(!status)status=odt?read_odt(r,w):read_word(r,w);
    if(status)return status;
    if(!rich_valid(w->doc))return OFFICE_INVALID;
    if(w->styles_lost)r->output->flags|=OFFICE_STYLES;
    return OFFICE_OK;
}
