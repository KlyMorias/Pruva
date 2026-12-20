#include "draw.h"
/* Character codes, Unicode extraction and drawing indices are deliberately
 * separate. A CID, an embedded glyph number and a Unicode scalar need not
 * bear any relation to one another. */
typedef struct {u32 unicode;u16 advance;bool known;} Code;
struct FontFace {
    Token source;
    FontFace *next;
    Typeface type;
    Code *blocks[256];
    const u8 *gids;u32 gid_bytes;
    int default_width,standard;
    bool embedded,wide,mac,symbolic,bold;
};
static Code *set_code(Canvas *c,FontFace *f,u32 key){
    if(key>65535)return NULL;
    int h=key>>8;
    if(!f->blocks[h])f->blocks[h]=zeroed(c->book,256*sizeof(Code));
    return f->blocks[h]?f->blocks[h]+(key&255):NULL;
}
static Code code_at(const FontFace *f,u32 key){
    if(key>=65536||!f->blocks[key>>8])return (Code){0};
    return f->blocks[key>>8][key&255];
}
static u32 decode_value(Token t,bool src){
    u8 b[16];int n=pdf_string(t,b,sizeof b);
    if(n<1)return 0xffffffffu;
    if(n==1)return b[0];
    if(src&&n!=2)return 0xffffffffu;
    u32 v=b[0]*256u+b[1];
    if(v>=0xd800&&v<=0xdbff&&n>=4){
        u32 lo=b[2]*256u+b[3];
        if(lo>=0xdc00&&lo<=0xdfff)return 65536+(v-0xd800)*1024+lo-0xdc00;
    }
    if(v>=0xd800&&v<=0xdfff)return 0xfffd;
    return v;
}
static void unicode_table(Canvas *c,FontFace *f,Token dict){
    if(dict.kind!=PDF_DICT)return;
    Book *b=c->book;
    StreamData data=pdf_decode(b,dict);
    if(!data.p||data.jpeg){c->result->omitted|=OMIT_TEXT;return;}
    Scan s=stream_view(data);
    int mode=0;
    while(s.p!=s.end&&!b->error){
        Token t=pdf_read(b,&s,false);
        if(!t.kind)break;
        if(op(t,"beginbfchar")){mode=1;continue;}
        if(op(t,"beginbfrange")){mode=2;continue;}
        if(!mode)continue;
        if(!is_string(t)){mode=0;continue;}
        u32 first=decode_value(t,true),last=first;
        if(mode==2)last=decode_value(pdf_read(b,&s,false),true);
        Token to=pdf_read(b,&s,false);
        if(first>last||last>=65536||!spend(b,(last-first+1)*12))continue;
        bool array=to.kind==PDF_ARRAY;Scan a=members(to);
        u32 u=array?0:decode_value(to,false);
        if(!array&&u>0x10ffff)continue;
        for(u32 k=first;k<=last;k++,u++){
            if(array)u=decode_value(pdf_read(b,&a,false),false);
            if(u>0x10ffff)break;
            Code *p=set_code(c,f,k);if(!p)return;
            p->unicode=u;
        }
    }
}
static int glyph_name(Token v){
    if(v.kind!=PDF_NAME)return 0;
    if(v.n==1)return v.p[0];
    if(v.n==7&&!memcmp(v.p,"uni",3)){
        int x=0;
        for(int i=3;i<7;i++){int u=nibble(v.p[i]);if(u<0)return 0;x=x*16+u;}
        return x;
    }
    static const struct {const char *s;int value;} special[]={
        {"dotlessi",305},{"Idotaccent",304},{"Gbreve",286},{"gbreve",287},
        {"Scedilla",350},{"scedilla",351},{"Ccedilla",199},{"ccedilla",231},
        {"Udieresis",220},{"udieresis",252},{"Odieresis",214},{"odieresis",246},
        {"adieresis",228},{"Aring",197},{"space",32},{"quotesingle",39},
        {"period",46},{"comma",44},{"hyphen",45},{"minus",0x2212},{"colon",58},
        {"endash",8211},{"emdash",8212},{"quotedbl",34},{"quotedblleft",8220},
        {"quotedblright",8221},{"quoteleft",8216},{"quoteright",8217},{"Euro",8364},
        {"bullet",8226},{"ellipsis",8230},{"fi",0xfb01},{"fl",0xfb02},{"fi.liga",0xfb01}
    };
    for(int i=0;i<COUNT(special);i++)if(literal(v,special[i].s))return special[i].value;
    return 0;
}
static u32 basic(const FontFace *f,u32 value){
    static const u16 table[]={
        8364,0,8218,402,8222,8230,8224,8225,710,8240,352,8249,338,0,381,0,
        0,8216,8217,8220,8221,8226,8211,8212,732,8482,353,8250,339,0,382,376
    };
    static const u16 mac[]={
        196,197,199,201,209,214,220,225,224,226,228,227,229,231,233,232,
        234,235,237,236,238,239,241,243,242,244,246,245,250,249,251,252
    };
    if(!f->wide&&value>=128&&value<160)return f->mac?mac[value-128]:table[value-128];
    if(f->wide&&value>=0xd800&&value<=0xdfff)return 0xfffd;
    return value;
}
static int standard(const FontFace *f,u32 ch){
    /* Times and Helvetica metric widths used for PDF Base14 fonts without
     * explicit widths. Substitution uses the bundled unhinted face. */
    static const u16 helvetica[95]={
        278,278,355,556,556,889,667,191,333,333,389,584,278,333,278,278,
        556,556,556,556,556,556,556,556,556,556,278,278,584,584,584,556,
        1015,667,667,722,722,667,611,778,722,278,500,667,556,833,722,778,
        667,778,722,667,611,722,667,944,667,667,611,278,278,278,469,556,
        333,556,556,500,556,556,278,556,556,222,222,500,222,833,556,556,
        556,556,333,500,278,556,500,722,500,500,500,334,260,334,584
    };
    static const u16 bold[95]={
        278,333,474,556,556,889,722,238,333,333,389,584,278,333,278,278,
        556,556,556,556,556,556,556,556,556,556,333,333,584,584,584,611,
        975,722,722,722,722,667,611,778,722,278,556,722,611,833,722,778,
        667,778,722,667,611,722,667,944,667,667,611,333,278,333,584,556,
        333,556,611,556,611,556,333,611,611,278,278,556,278,889,611,611,
        611,611,389,556,333,611,556,778,556,556,500,389,280,389,584
    };
    static const u16 times[95]={
        250,333,408,500,500,833,778,180,333,333,500,564,250,333,250,278,
        500,500,500,500,500,500,500,500,500,500,278,278,564,564,564,444,
        921,722,667,667,722,611,556,722,722,333,389,722,611,889,722,722,
        556,722,667,556,611,722,722,944,722,722,611,333,278,333,469,500,
        333,444,500,444,500,444,333,500,500,278,278,500,278,778,500,500,
        500,500,333,389,278,500,500,722,500,500,444,480,200,480,541
    };
    if(f->standard==1)return 600;
    if(ch<32||ch>126)return -1;
    return (f->standard==2?times:f->bold?bold:helvetica)[ch-32];
}
static void width(Canvas *c,FontFace *f,int key,Token t){
    if(t.kind!=PDF_NUMBER)return;
    Code *p=set_code(c,f,key);
    if(p){p->advance=(int)bound(real(t,0)+.5,0,65535);p->known=true;}
}
static void widths(Canvas *c,FontFace *f,Token font){
    Book *b=c->book;
    if(!f->wide){
        int key=pdf_integer(b,font,"FirstChar",0);
        Scan s=members(pdf_get(b,font,"Widths"));
        while(s.p!=s.end&&key>=0&&key<65536&&!b->error){
            Token t=pdf_resolve(b,pdf_read(b,&s,true));
            if(!t.kind)break;
            width(c,f,key++,t);
        }
        return;
    }
    f->default_width=clamp(pdf_integer(b,font,"DW",1000),0,65535);
    Scan s=members(pdf_get(b,font,"W"));
    while(s.p!=s.end&&!b->error){
        int key=number(pdf_read(b,&s,true),-1);
        if(key<0||key>65535)break;
        Token after=pdf_resolve(b,pdf_read(b,&s,true));
        if(after.kind==PDF_ARRAY){
            Scan a=members(after);
            while(a.p!=a.end&&key<=65535&&!b->error){
                Token t=pdf_read(b,&a,true);if(!t.kind)break;
                width(c,f,key++,t);
            }
        }else{
            int end=number(after,-1);
            Token advance=pdf_read(b,&s,true);
            if(end>65535||end<key||!spend(b,(end-key+1)*6))break;
            while(key<=end)width(c,f,key++,advance);
        }
    }
}
bool paper_bold(Book *b,const u8 *font,u32 size){
    Typeface type;
    if(!b||!typeface_open(&type,font,size))return false;
    b->bold=type;return true;
}
FontFace *face(Canvas *c,Token resources,Token key){
    Book *b=c->book;
    Token font=pdf_named(b,pdf_get(b,resources,"Font"),key);
    for(FontFace *it=c->faces;it;it=it->next)if(same(font,it->source))return it;
    if(++c->fonts>96){b->error=PAPER_LIMIT;return NULL;}
    FontFace *f=zeroed(b,sizeof *f);if(!f)return NULL;
    f->source=font;f->next=c->faces;c->faces=f;
    f->default_width=-1;
    font=pdf_resolve(b,font);
    Token basename=pdf_get(b,font,"BaseFont");
    if(basename.n>=7&&!memcmp(basename.p,"Courier",7))f->standard=1;
    if(basename.n>=5&&!memcmp(basename.p,"Times",5))f->standard=2;
    for(u32 i=0;i+4<=basename.n;i++)if(!memcmp(basename.p+i,"Bold",4))f->bold=true;
    Token encoding=pdf_get(b,font,"Encoding");
    Token differences=pdf_get(b,encoding,"Differences");
    if(encoding.kind==PDF_DICT)encoding=pdf_get(b,encoding,"BaseEncoding");
    f->mac=name(encoding,"MacRomanEncoding");
    Scan diff=members(differences);int index=-1;
    while(diff.p!=diff.end&&!b->error){
        Token t=pdf_read(b,&diff,true);if(!t.kind)break;
        if(t.kind==PDF_NUMBER)index=number(t,-1);
        else if(index>=0&&index<256){
            Code *code=set_code(c,f,index++);if(!code)break;
            code->unicode=glyph_name(t);
        }
    }
    unicode_table(c,f,pdf_get(b,font,"ToUnicode"));
    if(name(pdf_get(b,font,"Subtype"),"Type0")){
        f->wide=true;
        if(!name(encoding,"Identity-H"))c->result->omitted|=OMIT_FONT;
        Scan desc=members(pdf_get(b,font,"DescendantFonts"));
        font=pdf_resolve(b,pdf_read(b,&desc,true));
        Token gids=pdf_get(b,font,"CIDToGIDMap");
        if(gids.kind==PDF_DICT){
            StreamData d=pdf_decode(b,gids);
            if(!d.jpeg){f->gids=d.p;f->gid_bytes=d.n;}
        }
    }
    widths(c,f,font);
    Token descriptor=pdf_get(b,font,"FontDescriptor");
    f->symbolic=(pdf_integer(b,descriptor,"Flags",0)&4)!=0;
    Token fontfile=pdf_get(b,descriptor,"FontFile2");
    if(fontfile.kind==PDF_DICT){
        StreamData raw=pdf_decode(b,fontfile);
        f->embedded=!raw.jpeg&&typeface_open(&f->type,raw.p,raw.n);
    }
    if(!f->embedded){f->type=f->bold&&b->bold.units?b->bold:c->fallback;}
    return f;
}
static void remember_text(Canvas *c,u32 code,Affine m,double w){
    if(!code)return;
    PaperPage *dest=c->result;
    if(dest->count==PAPER_LETTERS){dest->omitted|=OMIT_TEXT;return;}
    Point p[4]={map(m,0,-.22),map(m,0,.84),map(m,w,.84),map(m,w,-.22)};
    double x=p[0].x,r=x,y=p[0].y,b=y;
    for(int i=1;i<4;i++){
        x=dmin(x,p[i].x);r=dmax(r,p[i].x);y=dmin(y,p[i].y);b=dmax(b,p[i].y);
    }
    Bounds q=crop(c->g.area,(Bounds){floor_int(x),floor_int(y),ceil_int(r),ceil_int(b)});
    if(!empty(q))dest->text[dest->count++]=(PaperLetter){code,q.left,q.top,q.right-q.left,q.bottom-q.top};
}
static void character(Canvas *c,u32 ch){
    Graphics *g=&c->g;FontFace *f=g->font;
    Code code=code_at(f,ch);
    if(!f->embedded)c->result->omitted|=OMIT_FONT;
    u32 unicode=code.unicode?code.unicode:basic(f,ch);
    if(!unicode||unicode>0x10ffff)unicode=0xfffd;
    int glyph=0;
    if(f->wide&&f->embedded){
        if(!f->gids)glyph=ch;
        else if(ch*2+1<f->gid_bytes)glyph=f->gids[ch*2]*256+f->gids[ch*2+1];
    }else{
        if(f->embedded&&f->symbolic)glyph=typeface_index(&f->type,ch);
        if(!glyph)glyph=typeface_index(&f->type,unicode);
        if(!glyph&&f->embedded&&!f->wide)glyph=typeface_index(&f->type,ch);
        if(!glyph&&f->embedded&&ch<=255)glyph=typeface_index(&f->type,ch+0xf000);
    }
    const Typeface *font=&f->type;
    if(!glyph||glyph>=font->count){
        if(f->embedded)c->result->omitted|=OMIT_FONT;
        font=&c->fallback;
        glyph=typeface_index(font,unicode);
        if(!glyph)glyph=typeface_index(font,0xfffd);
    }
    double native=(double)typeface_width(font,glyph)/font->units;
    int width=code.known?code.advance:f->default_width;
    if(width<0&&!f->embedded)width=standard(f,unicode);
    double advance=width<0?native:width*.001;
    Affine m=concat(concat(g->matrix,g->tm),(Affine){g->size*g->scale,0,0,g->size,0,g->rise});
    remember_text(c,unicode,m,advance);
    if(!f->embedded&&native>.001&&advance>0)m.a*=bound(advance/native,.45,1.45);
    if(glyph&&!draw_letter(c,glyph,font,m))c->result->omitted|=OMIT_FONT;
    double dx=(advance*g->size+g->spacing+((!f->wide&&ch==32)?g->word:0))*g->scale;
    g->tm=translate(g->tm,dx,0);
}
void write_string(Canvas *c,Token t){
    if(!c->g.font||!is_string(t)){c->result->omitted|=OMIT_TEXT;return;}
    Book *b=c->book;
    u32 mark=b->used;u8 *data=space(b,t.n);if(!data)return;
    int n=pdf_string(t,data,t.n);
    if(n<0)c->result->omitted|=OMIT_TEXT;
    for(int i=0;i<n&&!b->error;){
        u32 code=data[i++];
        if(c->g.font->wide){
            if(i==n){c->result->omitted|=OMIT_TEXT;break;}
            code=code*256+data[i++];
        }
        character(c,code);
    }
    b->used=mark;
}
