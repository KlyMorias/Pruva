/* Self-contained PDF 1.7 publication. Every page uses real text, a
 * CID mapping to an embedded TrueType font and a Unicode extraction map.
 * User strings never enter the PDF grammar unescaped. */
#include "print.h"
#include "flow.h"
#include "input.h"
#include "typeface.h"
#include "inflate.h"

enum { CIDS=8192,PAGE_LIMIT=1024,FIRST_PAGE=11,OBJECTS=FIRST_PAGE+PAGE_LIMIT*2 };
typedef struct {
    Publication *doc;
    const char *title;
    int w,h,y,glyphs,objects;
    u32 off[OBJECTS],codes[CIDS],mark;
    u16 cid[CIDS],indices[CIDS],widths[CIDS];
    bool bad,image;
    Typeface font;
} Print;
static void raw(Print *p,const void *data,u32 bytes){
    Publication *d=p->doc;
    if(p->bad||bytes>d->capacity-d->bytes){p->bad=true;return;}
    memcpy(d->output+d->bytes,data,bytes);d->bytes+=bytes;
}
static void put(Print *p,const char *text){raw(p,text,strlen(text));}
static void putf(Print *p,const char *spec,...) __attribute__((format(printf,2,3)));
static void putf(Print *p,const char *spec,...){
    if(p->bad)return;
    va_list va;va_start(va,spec);char buf[384];
    int n=vfmt(buf,sizeof buf,spec,va);va_end(va);
    if(n==sizeof buf-1){p->bad=true;return;}
    raw(p,buf,n);
}
static void object(Print *p,int id){
    if(id<=0||id>=OBJECTS||p->off[id]){p->bad=true;return;}
    p->objects=max(p->objects,id);
    p->off[id]=p->doc->bytes;
    putf(p,"%d 0 obj\n",id);
}
static void start_stream(Print *p,int id,const char *extra){
    object(p,id);putf(p,"<<%s /Length ",extra);
    p->mark=p->doc->bytes;put(p,"0000000000 >>\nstream\n");
}
static void end_stream(Print *p){
    if(p->bad)return;
    u32 size=p->doc->bytes-p->mark-(sizeof("0000000000 >>\nstream\n")-1);
    char n[12];FMT(n,"%010u",size);
    memcpy(p->doc->output+p->mark,n,10);
    put(p,"\nendstream\nendobj\n");
}
static void packed_stream(Print *p,int id,const char *extra,const u8 *src,u32 n){
    char tag[190];FMT(tag,"%s /Filter /FlateDecode",extra);
    start_stream(p,id,tag);
    if(p->bad)return;
    Publication *d=p->doc;
    u32 bytes=zlib_pack(src,n,d->output+d->bytes,d->capacity-d->bytes);
    if(!bytes){p->bad=true;return;}
    d->bytes+=bytes;
    end_stream(p);
}
static int units(Print *p,int value){
    int scale=p->font.units;
    return (value*1000+(value<0?-scale/2:scale/2))/scale;
}
static int cid(Print *p,u32 c){
    if(c<32)c=' ';
    int i=(c*2654435761u)>>(32-13);
    while(p->cid[i]){
        int index=p->cid[i];if(p->codes[index]==c)return index;
        i=(i+1)&(CIDS-1);
    }
    if(p->glyphs>=CIDS-1){p->bad=true;return 0;}
    int index=++p->glyphs;
    p->cid[i]=index;p->codes[index]=c;
    int glyph=typeface_index(&p->font,c);
    if(!glyph){glyph=typeface_index(&p->font,0xfffd);p->doc->substituted++;}
    p->indices[index]=glyph;
    p->widths[index]=units(p,typeface_width(&p->font,glyph));
    return index;
}
static void hex(Print *p,u32 n){
    const char *t="0123456789ABCDEF";
    char code[4]={t[n>>12&15],t[n>>8&15],t[n>>4&15],t[n&15]};
    raw(p,code,4);
}
static void unicode(Print *p,u32 c){
    if(c<=65535)hex(p,c);
    else{c-=65536;hex(p,0xd800+(c>>10));hex(p,0xdc00+(c&1023));}
}
static void fonts(Print *p){
    object(p,3);
    put(p,"<< /Type /Font /Subtype /Type0 /BaseFont /DejaVuSans /Encoding /Identity-H /DescendantFonts [4 0 R] /ToUnicode 7 0 R >>\nendobj\n");
    object(p,4);
    put(p,"<< /Type /Font /Subtype /CIDFontType2 /BaseFont /DejaVuSans /CIDSystemInfo << /Registry (Adobe) /Ordering (Identity) /Supplement 0 >> /FontDescriptor 5 0 R /CIDToGIDMap 8 0 R /W [1 [");
    for(int i=1;i<=p->glyphs;i++)putf(p,"%u ",p->widths[i]);
    put(p,"]] >>\nendobj\n");
    object(p,5);
    Typeface *f=&p->font;
    putf(p,"<< /Type /FontDescriptor /FontName /DejaVuSans /Flags 32 /FontBBox [%d %d %d %d] /ItalicAngle 0 /Ascent %d /Descent %d /CapHeight 729 /StemV 82 /FontFile2 6 0 R >>\nendobj\n",
         units(p,f->x0),units(p,f->y0),units(p,f->x1),units(p,f->y1),units(p,f->ascent),units(p,f->descent));
    char size[36];FMT(size," /Length1 %u",p->doc->font_bytes);
    packed_stream(p,6,size,p->doc->font,p->doc->font_bytes);
    start_stream(p,7,"");
    put(p,"/CIDInit /ProcSet findresource begin\n12 dict begin\nbegincmap\n/CIDSystemInfo << /Registry (Adobe) /Ordering (UCS) /Supplement 0 >> def\n/CMapName /Pruva-UCS def\n/CMapType 2 def\n1 begincodespacerange\n<0000> <FFFF>\nendcodespacerange\n");
    for(int i=1;i<=p->glyphs;){
        int n=min(100,p->glyphs+1-i);
        putf(p,"%d beginbfchar\n",n);
        for(int j=0;j<n;j++,i++){
            put(p,"<");hex(p,i);put(p,"> <");unicode(p,p->codes[i]);put(p,">\n");
        }
        put(p,"endbfchar\n");
    }
    put(p,"endcmap\nCMapName currentdict /CMap defineresource pop\nend\nend\n");end_stream(p);
    start_stream(p,8,"");
    for(int i=0;i<=p->glyphs;i++){
        u8 b[2]={p->indices[i]>>8,p->indices[i]&255};
        raw(p,b,2);
    }
    end_stream(p);
}
static void write_text(Print *p,int x,int y,int size,const char *s,const char *end,int width){
    putf(p,"BT /F %d Tf %d %d Td <",size,x,y);
    int remaining=width*1000;
    while(*s&&(!end||s<end)){
        u32 c=utf8_next(&s);
        for(int i=0;i<(c=='\t'?4:1);i++){
            int code=cid(p,c);
            if((remaining-=size*p->widths[code])<0){s="";break;}
            hex(p,code);
        }
    }
    put(p,"> Tj ET\n");
}
static const char *wrap(Print *p,const char *s,int width,int size,const char **next){
    const char *br=NULL,*last=s;
    int remaining=width*1000;
    while(*s&&*s!='\r'&&*s!='\n'){
        const char *before=s;
        u32 c=utf8_next(&s);
        if((c==' '||c=='\t')&&before>last)br=before;
        remaining-=size*p->widths[cid(p,c)]*(c=='\t'?4:1);
        if(remaining<0&&before>last){
            if(br){*next=br+1;return br;}
            *next=before;return before;
        }
    }
    const char *end=s;
    if(*s=='\r')s++;
    if(*s=='\n')s++;
    *next=s;
    return end;
}
static Print *start(Publication *d,const char *title,bool landscape){
    if(!d||!d->font||!d->output||!title)return NULL;
    d->bytes=d->pages=d->substituted=0;
    Print *p=page_acquire(sizeof(Print));if(!p)return NULL;
    p->doc=d;p->w=landscape?842:595;p->h=landscape?595:842;
    p->title=title;
    if(!typeface_open(&p->font,d->font,d->font_bytes)){
        page_release(p);return NULL;
    }
    put(p,"%PDF-1.7\n%\xe2\xe3\xcf\xd3\n");
    object(p,1);put(p,"<< /Type /Catalog /Pages 2 0 R /Lang (tr-TR) >>\nendobj\n");
    object(p,9);put(p,"<< /Producer (Pruva) /Title <FEFF");
    const char *t=title;
    for(int j=0;*t&&j<160;j++)unicode(p,utf8_next(&t));
    put(p,"> >>\nendobj\n");
    return p;
}
static void page(Print *p){
    if(p->doc->pages)end_stream(p);
    if(p->doc->pages>=PAGE_LIMIT){p->bad=true;return;}
    int n=FIRST_PAGE+p->doc->pages++*2;
    object(p,n);
    putf(p,"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 %d %d] /Resources << /Font << /F 3 0 R >> %s >> /Contents %d 0 R >>\nendobj\n",p->w,p->h,p->image?"/XObject << /Im 10 0 R >>":"",n+1);
    start_stream(p,n+1,"");
    putf(p,"0.09 0.36 0.50 rg 44 %d 26 3 re f\n",p->h-40);
    write_text(p,44,p->h-68,17,p->title,NULL,p->w-88);
    putf(p,"0.83 0.86 0.89 rg 44 45 %d 1 re f\n",p->w-88);
    put(p,"0.29 0.36 0.42 rg\n");
    write_text(p,44,27,9,"Pruva",NULL,92);
    char number[24];FMT(number,"%u",p->doc->pages);
    write_text(p,p->w-63,27,9,number,NULL,42);
    put(p,"0.06 0.12 0.17 rg\n");
    p->y=p->h-98;
}
static bool finish(Print *p){
    Publication *d=p->doc;
    if(!p->bad){
        end_stream(p);
        if(!p->image){
            object(p,10);put(p,"null\nendobj\n");
        }
        fonts(p);
        object(p,2);
        putf(p,"<< /Type /Pages /Count %u /Kids [",d->pages);
        for(u32 i=0;i<d->pages;i++)putf(p,"%u 0 R ",FIRST_PAGE+2*i);
        put(p,"] >>\nendobj\n");
        u32 xref=d->bytes;
        putf(p,"xref\n0 %d\n0000000000 65535 f \n",p->objects+1);
        for(int i=1;i<=p->objects;i++)putf(p,"%010u 00000 n \n",p->off[i]);
        putf(p,"trailer\n<< /Size %d /Root 1 0 R /Info 9 0 R >>\nstartxref\n%u\n%%%%EOF\n",p->objects+1,xref);
    }
    if(p->bad)d->bytes=d->pages=0;
    page_release(p);return d->bytes>0&&d->pages>0;
}
bool publish_text(Publication *d,const char *title,const char *text){
    if(!text)return false;
    Print *p=start(d,title,false);if(!p)return false;
    page(p);
    while(*text&&!p->bad){
        if(p->y<60)page(p);
        const char *next;
        const char *end=wrap(p,text,p->w-88,11,&next);
        write_text(p,44,p->y,11,text,end,p->w-88);
        p->y-=17;text=next;
    }
    return finish(p);
}
bool publish_image(Publication *d,const char *title,const u32 *pixels,int w,int h){
    if(!pixels||w<1||h<1||w>8192||h>8192||w*h>8*1024*1024)return false;
    Print *p=start(d,title,w>h);if(!p)return false;
    p->image=true;
    u8 *rgb=page_acquire(w*h*3);
    if(!rgb){page_release(p);return false;}
    for(int i=0;i<w*h;i++){
        rgb[i*3]=pixels[i]>>16;rgb[i*3+1]=pixels[i]>>8;rgb[i*3+2]=pixels[i];
    }
    char extra[154];
    FMT(extra," /Type /XObject /Subtype /Image /Width %d /Height %d /ColorSpace /DeviceRGB /BitsPerComponent 8",w,h);
    packed_stream(p,10,extra,rgb,w*h*3);page_release(rgb);
    page(p);
    int width=p->w-88,height=p->h-150;
    if(w*height>width*h)height=max(1,width*h/w);
    else width=max(1,height*w/h);
    putf(p,"q %d 0 0 %d %d %d cm /Im Do Q\n",width,height,(p->w-width)/2,57+(p->h-150-height)/2);
    return finish(p);
}
/* One band of columns per page group. Repeated letter/number headings and
 * wrapping keep wide, multiline tables readable. Rows can span pages. */
static void table_head(Print *p,int first,int count,int width){
    page(p);p->y-=6;
    putf(p,"0.08 0.32 0.43 rg 44 %d %d 22 re f 1 g\n",p->y-6,count*width+34);
    for(int i=0;i<count;i++){
        char label[2]={(char)('A'+first+i),0};
        write_text(p,83+i*width,p->y+1,10,label,NULL,width-8);
    }
    p->y-=22;
}
bool publish_cells(Publication *d,const char *title,CalcTable *book,Range range){
    if(!book||!book->data||!in_sheet(range.row,range.col)||!in_sheet(range.last_row,range.last_col)||
       range.row>range.last_row||range.col>range.last_col)return false;
    Print *p=start(d,title,true);if(!p)return false;
    const int band=6;
    for(int x=range.col;x<=range.last_col&&!p->bad;x+=band){
        int count=min(band,range.last_col-x+1),width=(p->w-122)/count;
        table_head(p,x,count,width);
        for(int y=range.row;y<=range.last_row&&!p->bad;y++){
            char temp[6][CELL_LIMIT];
            const char *values[6];
            for(int i=0;i<count;i++)values[i]=sheet_display(book,y,x+i,temp[i],CELL_LIMIT);
            bool more=false,first=true;
            do{
                if(p->y<60){table_head(p,x,count,width);first=true;}
                putf(p,y&1?"0.92 0.96 0.98 rg 44 %d %d 16 re f\n":"0.98 g 44 %d %d 16 re f\n",p->y-5,count*width+34);
                if(first){
                    put(p,"0.11 0.30 0.46 rg\n");
                    char label[12];FMT(label,"%d",y+1);
                    write_text(p,49,p->y,9,label,NULL,25);
                }
                put(p,"0.07 0.12 0.17 rg\n");more=false;
                for(int i=0;i<count;i++){
                    if(!*values[i])continue;
                    const char *next,*end=wrap(p,values[i],width-12,9,&next);
                    write_text(p,83+i*width,p->y,9,values[i],end,width-12);
                    values[i]=next;
                    if(*next)more=true;
                }
                first=false;p->y-=16;
            }while(more&&!p->bad);
        }
    }
    return finish(p);
}

static int rich_measure(void *ctx,u32 c,int run,int mode,int *height){
    Print *p=ctx;int pt=rich_points_for(run,mode);
    *height=pt*3/2+1;
    return (pt*64*p->widths[cid(p,c)]+500)/1000*(c=='\t'?4:1);
}
static void rgb_ink(Print *p,u32 rgb){
    int r=(rgb>>16)*1000/255,g=(rgb>>8&255)*1000/255,b=(rgb&255)*1000/255;
    putf(p,"0.%03d 0.%03d 0.%03d rg 0.%03d 0.%03d 0.%03d RG\n",
         min(999,r),min(999,g),min(999,b),min(999,r),min(999,g),min(999,b));
}
static void rich_segment(Print *p,const RichText *d,int start,int end,int x,int y,int width){
    int style=d->run[start],mode=d->para[start],pt=rich_points_for(style,mode);
    bool italic=rich_italic(style,mode),bold=rich_bold(style,mode);
    put(p,"q\n");
    if(style&R_MARK)putf(p,"1 0.94 0.53 rg %d %d %d %d re f\n",x,y-pt/4,width,pt+pt/3);
    rgb_ink(p,rich_palette[rich_color(style)]);
    if(style&R_UNDERLINE)putf(p,"%d %d %d 0.7 re f\n",x,y-2,width);
    if(style&R_STRIKE)putf(p,"%d %d %d 0.8 re f\n",x,y+pt/3,width);
    putf(p,"BT /F %d Tf 1 0 %s 1 %d %d Tm ",pt,italic?"0.18":"0",x,y);
    if(bold)putf(p,"0.%02d w 2 Tr ",min(96,pt*3));
    put(p,"<");
    const char *s=d->text+start;
    while(s<d->text+end){
        u32 c=utf8_next(&s);
        for(int i=0;i<(c=='\t'?4:1);i++)hex(p,cid(p,c));
    }
    put(p,"> Tj ET Q\n");
}
bool publish_rich(Publication *d,const char *title,const RichText *doc){
    if(!rich_valid(doc))return false;
    Print *p=start(d,title,false);if(!p)return false;
    RichMetrics m={595,842,50,87,55,0,25,rich_measure,p};
    int total=doc->length+1;
    RichLayout layout={.capacity=total,.lines=page_acquire(total*sizeof(RichLine))};
    if(!layout.lines||!rich_flow(&layout,doc,&m)||layout.pages>PAGE_LIMIT)p->bad=true;
    int last=-1;
    for(int i=0;i<layout.count&&!p->bad;i++){
        RichLine line=layout.lines[i];
        if(line.page!=last){page(p);last=line.page;}
        int mode=doc->para[line.first],baseline=842-(line.top-last*842)-line.height*3/4;
        if(line.begin&&(mode&P_LIST)){
            char label[16];
            if(line.number)FMT(label,"%d.",line.number);else COPY(label,"•");
            write_text(p,line.x-m.indent,baseline,10,label,NULL,m.indent);
        }
        if((mode&P_STYLE)==P_QUOTE)
            putf(p,"q 0.10 0.44 0.54 rg %d %d 2 %d re f Q\n",line.x-12,baseline-line.height/4,line.height);
        int x=0,pos=line.first;
        while(pos<line.end&&!p->bad){
            int a=pos,off=x,h;
            do{
                const char *c=doc->text+pos;
                u32 cp=utf8_next(&c);
                x+=rich_measure(p,cp,doc->run[pos],mode,&h);
                pos=c-doc->text;
            }while(pos<line.end&&doc->run[pos]==doc->run[a]);
            rich_segment(p,doc,a,pos,line.x+((off+32)>>6),baseline,(x-off+32)>>6);
        }
    }
    if(layout.lines)page_release(layout.lines);
    return finish(p);
}
