#include "draw.h"
/* Passive graphics interpreter. There is no executor for document actions,
 * embedded applications, file specifications, scripts or external links. */
static Affine matrix(double *v){return (Affine){v[0],v[1],v[2],v[3],v[4],v[5]};}
static void rect(Canvas *c,double x,double y,double w,double h){
    Affine m=c->g.matrix;
    vertex(c,map(m,x,y),true);vertex(c,map(m,x+w,y),false);
    vertex(c,map(m,x+w,y+h),false);vertex(c,map(m,x,y+h),false);
    close_path(c);
}
static void external(Canvas *c,Token resources,Token key){
    Book *b=c->book;
    Token x=pdf_resolve(b,pdf_named(b,pdf_get(b,resources,"XObject"),key));
    Token type=pdf_get(b,x,"Subtype");
    if(name(type,"Image")){draw_image(c,x);return;}
    if(!name(type,"Form")){c->result->omitted|=OMIT_OBJECT;return;}
    if(++c->form_depth>10){b->error=PAPER_LIMIT;return;}
    Graphics old=c->g;
    double a[6];
    if(pdf_numbers(b,pdf_get(b,x,"Matrix"),a,6))c->g.matrix=concat(old.matrix,matrix(a));
    if(pdf_numbers(b,pdf_get(b,x,"BBox"),a,4)){
        c->path->n=0;
        rect(c,a[0],a[1],a[2]-a[0],a[3]-a[1]);
        c->path->clip=1;render_path(c,false,false,false);
    }
    Token local=pdf_get(b,x,"Resources");
    if(local.kind==PDF_DICT)resources=local;
    StreamData buf=pdf_decode(b,x);
    if(!buf.p||buf.jpeg)c->result->omitted|=OMIT_OBJECT;
    else{
        Scan s=stream_view(buf);
        run_graphics(c,resources,&s);
    }
    c->path->n=c->path->clip=0;
    c->g=old;c->form_depth--;
}
static void adjust(Canvas *c,Token resources,Token key){
    Book *b=c->book;
    Token ext=pdf_resolve(b,pdf_named(b,pdf_get(b,resources,"ExtGState"),key));
    Token alpha=pdf_get(b,ext,"ca");
    if(alpha.kind)c->g.fill.alpha=channel(real(alpha,1))+1;
    alpha=pdf_get(b,ext,"CA");if(alpha.kind)c->g.stroke.alpha=channel(real(alpha,1))+1;
    Token mode=pdf_get(b,ext,"BM"),mask=pdf_get(b,ext,"SMask");
    if((mode.kind&&!name(mode,"Normal")&&!name(mode,"Compatible"))||(mask.kind&&!name(mask,"None")))c->result->omitted|=OMIT_EFFECT;
    Token width=pdf_get(b,ext,"LW");
    if(width.kind)c->g.pen=real(width,c->g.pen);
}
static void next_line(Graphics *g,double dx,double dy){
    g->tm=g->line=translate(g->line,dx,dy);
}
static void show_array(Canvas *c,Token array){
    Graphics *g=&c->g;
    Scan s=members(array);
    while(s.p!=s.end&&!c->book->error){
        Token t=pdf_read(c->book,&s,false);
        if(!t.kind)break;
        if(is_string(t))write_string(c,t);
        else if(t.kind==PDF_NUMBER)g->tm=translate(g->tm,-real(t,0)*g->scale*g->size*.001,0);
    }
}
static u32 color(Canvas *c,double *v,int n){
    if(n==1)return pigment(v[0],v[0],v[0]);
    if(n==3)return pigment(v[0],v[1],v[2]);
    if(n==4){
        double l=1-v[3];
        return pigment((1-v[0])*l,(1-v[1])*l,(1-v[2])*l);
    }
    c->result->omitted|=OMIT_EFFECT;return 0;
}
#define IS(s) literal(t,s)
void run_graphics(Canvas *c,Token resources,Scan *s){
    Book *b=c->book;Graphics *g=&c->g;
    Path *path=c->path;int base=c->depth;
    Token args[32];double a[32];int n=0;
    while(!b->error&&s->p!=s->end){
        Token t=pdf_read(b,s,false);if(!t.kind)break;
        if(t.kind!=PDF_WORD){
            if(n>=COUNT(args)){b->error=PAPER_LIMIT;break;}
            args[n]=t;a[n]=real(t,0);n++;continue;
        }
        if(IS("q")){
            if(c->depth==COUNT(c->saved)){b->error=PAPER_LIMIT;break;}
            c->saved[c->depth++]=*g;
        }else if(IS("Q")){
            if(c->depth>base)*g=c->saved[--c->depth];
        }else if(IS("cm")&&n==6)g->matrix=concat(g->matrix,matrix(a));
        else if(IS("w")&&n==1)g->pen=a[0];
        else if(IS("m")&&n==2)vertex(c,map(g->matrix,a[0],a[1]),true);
        else if(IS("l")&&n==2)vertex(c,map(g->matrix,a[0],a[1]),false);
        else if(IS("re")&&n==4)rect(c,a[0],a[1],a[2],a[3]);
        else if(IS("c")&&n==6)cubic(c,map(g->matrix,a[0],a[1]),map(g->matrix,a[2],a[3]),map(g->matrix,a[4],a[5]));
        else if((IS("v")||IS("y"))&&n==4&&path->n){
            Point pt=map(g->matrix,a[0],a[1]),end=map(g->matrix,a[2],a[3]);
            cubic(c,IS("v")?path->v[path->n-1].pt:pt,IS("y")?end:pt,end);
        }else if(IS("h"))close_path(c);
        else if(IS("W")||IS("W*"))path->clip=t.n==2?2:1;
        else if(IS("n"))render_path(c,false,false,false);
        else if(IS("f")||IS("F")||IS("f*"))render_path(c,true,t.n==2,false);
        else if(IS("s")||IS("S")||IS("B")||IS("B*")||IS("b")||IS("b*")){
            if(t.p[0]=='s'||t.p[0]=='b')close_path(c);
            render_path(c,(t.p[0]|32)=='b',t.n==2,true);
        }else if(IS("g")||IS("rg")||IS("k")||IS("sc")||IS("scn"))g->fill.rgb=color(c,a,n);
        else if(IS("G")||IS("RG")||IS("K")||IS("SC")||IS("SCN"))g->stroke.rgb=color(c,a,n);
        else if(IS("gs")&&n==1)adjust(c,resources,args[0]);
        else if(IS("Do")&&n==1)external(c,resources,args[0]);
        else if(IS("BT"))g->line=g->tm=IDENTITY;
        else if(IS("Tf")&&n==2){g->font=face(c,resources,args[0]);g->size=a[1];}
        else if(IS("Tc")&&n==1)g->spacing=a[0];
        else if(IS("Tw")&&n==1)g->word=a[0];
        else if(IS("Tz")&&n==1)g->scale=a[0]*.01;
        else if(IS("Tr")&&n==1){g->mode=(int)a[0];if(g->mode>=4)c->result->omitted|=OMIT_CLIP;}
        else if(IS("Ts")&&n==1)g->rise=a[0];
        else if(IS("TL")&&n==1)g->leading=a[0];
        else if(IS("Tm")&&n==6)g->tm=g->line=matrix(a);
        else if((IS("Td")||IS("TD"))&&n==2){
            if(IS("TD"))g->leading=-a[1];
            next_line(g,a[0],a[1]);
        }else if(IS("T*"))next_line(g,0,-g->leading);
        else if(IS("Tj")&&n==1)write_string(c,args[0]);
        else if(IS("TJ")&&n==1)show_array(c,args[0]);
        else if((IS("'")&&n==1)||(IS("\"")&&n==3)){
            if(n==3){g->word=a[0];g->spacing=a[1];}
            next_line(g,0,-g->leading);write_string(c,args[n-1]);
        }else if(IS("BI")){
            /* Skip the inline image payload as one unit, never as commands. */
            c->result->omitted|=OMIT_IMAGE;
            while(s->end-s->p>=4){
                const u8 *x=s->p++;
                if(ws(x[0])&&x[1]=='E'&&x[2]=='I'&&ws(x[3])){s->p=x+4;break;}
            }
            if(s->end-s->p<4)s->p=s->end;
        }else if(IS("sh"))c->result->omitted|=OMIT_EFFECT;
        n=0;
    }
    c->depth=base;
}
#undef IS
static Affine page_matrix(const Leaf *l,int rotation,int w,int h){
    double dx=l->x1-l->x0,dy=l->y1-l->y0;
    int angle=(l->angle+rotation)%360;
    Affine m;
    if(angle==90)m=(Affine){0,h/dx,w/dy,0,0,0};
    else if(angle==180)m=(Affine){-w/dx,0,0,h/dy,w,0};
    else if(angle==270)m=(Affine){0,-h/dx,-w/dy,0,w,h};
    else m=(Affine){w/dx,0,0,-h/dy,0,h};
    return translate(m,-l->x0,-l->y0);
}
static Scan contents(Book *b,Token t){
    if(t.kind==PDF_DICT){
        StreamData s=pdf_decode(b,t);
        if(!s.p||s.jpeg)b->error=PAPER_UNSUPPORTED;
        return stream_view(s);
    }
    if(t.kind!=PDF_ARRAY)return (Scan){0};
    /* Several content streams form one logical graphics program. Keep q/Q
     * and text state across their boundaries, as required for edited pages. */
    Scan a=members(t);u32 start=b->used;
    while(a.p!=a.end&&!b->error){
        Token ref=pdf_read(b,&a,true);if(!ref.kind)break;
        u32 pos=b->used;
        StreamData d=pdf_decode(b,pdf_resolve(b,ref));
        if(!d.p||d.jpeg||d.n>EXPANDED-(pos-start)){b->error=PAPER_UNSUPPORTED;break;}
        if(d.n+1>b->permanent-pos){b->error=PAPER_MEMORY;break;}
        u8 *out=(u8*)b+pos;
        memmove(out,d.p,d.n);out[d.n]='\n';b->used=pos+d.n+1;
        if(b->used-start>=EXPANDED){b->error=PAPER_LIMIT;break;}
    }
    u32 n=b->used-start;
    b->used=start;
    u8 *base=space(b,n);
    return base?(Scan){base,base+n}:(Scan){0};
}
int paper_render(Book *b,int page,int rotation,const u8 *font,u32 font_size,
                 u32 *image,int w,int h,PaperPage *result){
    if(!b||page<0||page>=b->pages)return PAPER_NO_PAGE;
    if(!image||!result||w<1||h<1||w>PAPER_MAX_SIDE||h>PAPER_MAX_SIDE||
       w*h>PAPER_PIXELS||rotation<0||rotation>=360||rotation%90)return PAPER_LIMIT;
    b->used=b->base;b->error=0;b->gas=180u<<20;b->depth=0;
    Canvas *c=zeroed(b,sizeof *c);if(!c)return b->error;
    c->path=zeroed(b,sizeof(Path));c->outline_path=zeroed(b,sizeof(Path));
    if(!c->path||!c->outline_path)return b->error;
    c->cache_free=512u<<10;c->cache=space(b,c->cache_free);
    if(!c->cache)return b->error;
    if(!typeface_open(&c->fallback,font,font_size))return PAPER_UNSUPPORTED;
    c->book=b;c->result=result;c->width=w;c->height=h;c->pixels=image;
    result->width=w;result->height=h;result->pages=b->pages;result->page=page;
    result->count=result->omitted=0;
    for(int i=0;i<w*h;i++)image[i]=0xffffff;
    Leaf *l=b->page+page;
    c->g=(Graphics){.area={0,0,w,h},.matrix=page_matrix(l,rotation,w,h),
        .tm=IDENTITY,.line=IDENTITY,.scale=1,.pen=1,.stroke={0,256},.fill={0,256}};
    Scan s=contents(b,pdf_get(b,l->object,"Contents"));
    if(s.p&&!b->error)run_graphics(c,l->resources,&s);
    return b->error;
}
