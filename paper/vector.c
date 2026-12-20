#include "draw.h"
void vertex(Canvas *c,Point p,bool move){
    Path *s=c->path;
    if(s->n==COUNT(s->v)){c->book->error=PAPER_LIMIT;return;}
    if(!s->n)move=true;
    s->v[s->n++]=(Vertex){p,move};
    if(move)s->start=p;
}
static bool equal(Point x,Point y){return x.x==y.x&&x.y==y.y;}
void close_path(Canvas *c){
    Path *s=c->path;
    if(s->n&&!equal(s->v[s->n-1].pt,s->start))vertex(c,s->start,false);
}
static Point middle(Point a,Point b){return (Point){(a.x+b.x)*.5,(a.y+b.y)*.5};}
static void curve(Canvas *c,Point a,Point b,Point d,Point e,int depth){
    if(c->book->error)return;
    double x=3*b.x-2*a.x-e.x,y=3*b.y-2*a.y-e.y;
    double z=3*d.x-2*e.x-a.x,w=3*d.y-2*e.y-a.y;
    if(depth>=9||dmax(x*x+y*y,z*z+w*w)<.35){vertex(c,e,false);return;}
    Point ab=middle(a,b),bd=middle(b,d),de=middle(d,e);
    Point l=middle(ab,bd),r=middle(bd,de),m=middle(l,r);
    curve(c,a,ab,l,m,depth+1);
    curve(c,m,r,de,e,depth+1);
}
void cubic(Canvas *c,Point u,Point v,Point end){
    Path *s=c->path;if(!s->n)return;
    curve(c,s->v[s->n-1].pt,u,v,end,0);
}
static Bounds bounds(Path *s){
    if(!s->n)return (Bounds){0};
    double x0=1.e6,y0=1.e6,x1=-1.e6,y1=-1.e6;
    for(int i=0;i<s->n;i++){
        Point p=s->v[i].pt;
        x0=dmin(x0,p.x);x1=dmax(x1,p.x);y0=dmin(y0,p.y);y1=dmax(y1,p.y);
    }
    return (Bounds){floor_int(x0),floor_int(y0),ceil_int(x1),ceil_int(y1)};
}
static bool rectangle(Path *s){
    if(s->n!=5||!equal(s->v[0].pt,s->v[4].pt))return false;
    for(int i=1;i<5;i++){
        Point a=s->v[i-1].pt,b=s->v[i].pt;
        if(s->v[i].move||(a.x!=b.x&&a.y!=b.y))return false;
    }
    return true;
}
static inline void span(Canvas *c,int start,int end,int left,int right){
    start=max(start,left*64);end=min(end,right*64);if(end<=start)return;
    int i=(start>>6)-left;
    if((start>>6)==((end-1)>>6)){c->cover[i]+=end-start;return;}
    c->cover[i++]+=64-(start&63);
    int last=((end-1)>>6)-left;
    while(i<last)c->cover[i++]+=64;
    c->cover[last]+=((end-1)&63)+1;
}
/* Four samples vertically per pixel, exact horizontal overlap on a
 * 1/64-pixel grid. Winding paths and parity paths share one converter. */
static void scanline(Canvas *c,int left,int right,double y,bool even){
    Path *s=c->path;
    Cross *xs=c->crossings;
    int n=0;
    for(int i=0,first=0;i<s->n;i++){
        Point a=s->v[i].pt;
        if(s->v[i].move)first=i;
        Point b=s->v[i+1==s->n||s->v[i+1].move?first:i+1].pt;
        if((a.y<=y)==(b.y<=y))continue;
        double x=a.x+(y-a.y)*(b.x-a.x)/(b.y-a.y);
        int k=n;
        while(k>0&&xs[k-1].x>x){xs[k]=xs[k-1];k--;}
        if(!spend(c->book,n-k+1))return;
        xs[k]=(Cross){x,b.y>a.y?1:-1};n++;
    }
    int winding=0,begin=0;
    for(int i=0;i<n;i++){
        int x=floor_int(bound(xs[i].x,left,right)*64+.5);
        if(winding)span(c,begin,x,left,right);
        begin=x;
        winding=even?!winding:winding+xs[i].dir;
    }
}
static void fill_path(Canvas *c,Bounds r,Mask *out,bool even){
    if(empty(r))return;
    int width=r.right-r.left;
    if(width>PAPER_MAX_SIDE||!spend(c->book,(u64)(c->path->n*4+width)*(r.bottom-r.top)))return;
    for(int y=r.top;y<r.bottom&&!c->book->error;y++){
        memset(c->cover,0,width*2);
        for(int i=0;i<4;i++)scanline(c,r.left,r.right,y+.125+i*.25,even);
        for(int x=0;x<width;x++){
            int v=min(255,c->cover[x]);
            if(out)out->a[(y-r.top)*out->stride+x]=v;
            else if(v)mark(c,r.left+x,y,c->g.fill,v);
        }
    }
}
static void stroke_path(Canvas *c){
    Affine m=c->g.matrix;
    double radius=bound(c->g.pen*(length2(m.a,m.b)+length2(m.c,m.d))*.25,.45,512);
    for(int i=1;i<c->path->n;i++){
        if(c->path->v[i].move)continue;
        Point a=c->path->v[i-1].pt,b=c->path->v[i].pt;
        double dx=b.x-a.x,dy=b.y-a.y,d=dx*dx+dy*dy;
        Bounds q=crop(c->g.area,(Bounds){floor_int(dmin(a.x,b.x)-radius-1),floor_int(dmin(a.y,b.y)-radius-1),
                        ceil_int(dmax(a.x,b.x)+radius+1),ceil_int(dmax(a.y,b.y)+radius+1)});
        if(empty(q))continue;
        if(!spend(c->book,(q.right-q.left)*(q.bottom-q.top)*3))return;
        for(int y=q.top;y<q.bottom;y++)for(int x=q.left;x<q.right;x++){
            double u=x+.5-a.x,v=y+.5-a.y;
            double t=d>0?bound((u*dx+v*dy)/d,0,1):0;
            double alpha=radius+.5-length2(t*dx-u,t*dy-v);
            if(alpha>0)mark(c,x,y,c->g.stroke,channel(alpha));
        }
    }
}
void render_path(Canvas *c,bool fill,bool even,bool stroke){
    Path *s=c->path;
    Bounds r=crop(c->g.area,bounds(s));
    if(fill)fill_path(c,r,NULL,even);
    if(stroke)stroke_path(c);
    if(s->clip){
        if(!empty(r)&&!rectangle(s)){
            u32 bytes=(r.right-r.left)*(r.bottom-r.top);
            if(bytes<left(c->book)/2){
                Mask mask={space(c->book,bytes),r,r.right-r.left};
                if(mask.a){
                    fill_path(c,r,&mask,s->clip==2);
                    Mask old=c->g.mask;
                    if(old.a&&!c->book->error){
                        for(int y=r.top;y<r.bottom;y++)for(int x=r.left;x<r.right;x++){
                            int j=(y-r.top)*mask.stride+x-r.left;
                            int k=(y-old.rect.top)*old.stride+x-old.rect.left;
                            mask.a[j]=(mask.a[j]*old.a[k]+127)/255;
                        }
                    }
                    c->g.mask=mask;
                }
            }else c->result->omitted|=OMIT_CLIP;
        }
        c->g.area=r;
    }
    s->n=s->clip=0;
}
static void quadratic(Canvas *c,Point a,Point b,Point d,int depth){
    if(c->book->error)return;
    Point h=middle(a,d);
    double x=h.x-b.x,y=h.y-b.y;
    if(depth>=8||x*x+y*y<.09){vertex(c,d,false);return;}
    Point l=middle(a,b),r=middle(b,d),m=middle(l,r);
    quadratic(c,a,l,m,depth+1);quadratic(c,m,r,d,depth+1);
}
static Point transform(Affine m,OutlinePoint o){return map(m,(double)o.x,(double)o.y);}
static void contour(Canvas *c,Affine m,const OutlinePoint *points,int n){
    Point a=transform(m,points[0]),b=transform(m,points[n-1]);
    Point start=points[0].on?a:points[n-1].on?b:middle(a,b);
    Point last=start,control={0};
    bool off=false;
    vertex(c,start,true);
    for(int i=points[0].on?1:0;i<n;i++){
        Point next=transform(m,points[i]);
        if(points[i].on){
            if(off)quadratic(c,last,control,next,0);
            else vertex(c,next,false);
            last=next;off=false;
        }else{
            if(off){
                Point mid=middle(control,next);
                quadratic(c,last,control,mid,0);
                last=mid;
            }
            control=next;off=true;
        }
    }
    if(off)quadratic(c,last,control,start,0);
    else close_path(c);
}
static void stamp(Canvas *c,const GlyphCache *g,int x,int y){
    int x0=x+g->x,y0=y+g->y;
    Bounds q=crop(c->g.area,(Bounds){x0,y0,x0+g->w,y0+g->h});
    if(empty(q)||!spend(c->book,(q.right-q.left)*(q.bottom-q.top)))return;
    for(int v=q.top;v<q.bottom;v++)for(int u=q.left;u<q.right;u++){
        int a=g->alpha[(v-y0)*g->w+u-x0];
        if(a)mark(c,u,v,c->g.fill,a==255?256:a);
    }
}
bool draw_letter(Canvas *c,int glyph,const Typeface *f,Affine m){
    if(!f->units||!spend(c->book,32))return false;
    int mode=c->g.mode&3;
    if(mode==3)return true;
    bool cacheable=m.b==0&&m.c==0&&!mode&&c->cache;
    int x=floor_int(m.e+.5),y=floor_int(m.f+.5);
    GlyphCache *g=c->masks+((u32)glyph*131u+(u32)((uintptr_t)c->g.font>>6))%COUNT(c->masks);
    if(cacheable&&g->alpha&&g->font==c->g.font&&g->glyph==glyph&&g->sx==m.a&&g->sy==m.d){
        stamp(c,g,x,y);return true;
    }
    if(!typeface_outline(f,glyph,&c->outline))return false;
    if(!c->outline.points)return true;
    Path *saved=c->path;
    c->path=c->outline_path;c->path->n=c->path->clip=0;
    double z=1./f->units;
    Affine font_matrix=concat(m,(Affine){z,0,0,z,0,0});
    if(cacheable){font_matrix.e=x;font_matrix.f=y;}
    for(int i=0,base=0;i<c->outline.contours&&!c->book->error;i++){
        int end=c->outline.ends[i];
        contour(c,font_matrix,c->outline.p+base,end-base);base=end;
    }
    Bounds r=bounds(c->path);
    int w=r.right-r.left,h=r.bottom-r.top;
    if(cacheable&&w>0&&h>0&&w<=192&&h<=192&&(u32)(w*h)<=c->cache_free){
        *g=(GlyphCache){c->g.font,glyph,m.a,m.d,r.left-x,r.top-y,w,h,c->cache};
        c->cache+=w*h;c->cache_free-=w*h;
        Mask bitmap={g->alpha,r,w};
        fill_path(c,r,&bitmap,false);stamp(c,g,x,y);
    }else render_path(c,mode!=1,false,mode!=0);
    c->path=saved;return !c->book->error;
}
