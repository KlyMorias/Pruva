#pragma once
#include "inside.h"
typedef struct {double x,y;} Point;
typedef struct {double a,b,c,d,e,f;} Affine;
typedef struct {int left,top,right,bottom;} Bounds;
typedef struct {u32 rgb,alpha;} Ink;
typedef struct FontFace FontFace;
typedef struct {Point pt;bool move;} Vertex;
typedef struct {int n;Vertex v[8192];Point start;int clip;} Path;
typedef struct {double x;int dir;} Cross;
typedef struct {u8 *a;Bounds rect;int stride;} Mask;
typedef struct {
    Bounds area;
    Mask mask;
    Affine matrix,tm,line;
    Ink fill,stroke;
    double pen,spacing,word,scale,leading,size,rise;
    int mode;
    FontFace *font;
} Graphics;
typedef struct {
    FontFace *font;
    int glyph;
    double sx,sy;
    int x,y,w,h;
    u8 *alpha;
} GlyphCache;
typedef struct {
    Book *book;
    int width,height;
    u32 *pixels;
    PaperPage *result;
    Graphics g,saved[96];
    int depth;
    Typeface fallback;
    int fonts,form_depth;
    FontFace *faces;
    Outline outline;
    GlyphCache masks[521];
    u32 cache_free;
    u8 *cache;
    Path *path,*outline_path;
    Cross crossings[8192];
    u16 cover[PAPER_MAX_SIDE];
} Canvas;
#define IDENTITY ((Affine){1,0,0,1,0,0})
static inline double dmin(double a,double b){return a<b?a:b;}
static inline double dmax(double a,double b){return a>b?a:b;}
static inline double bound(double x,double lo,double hi){return x>lo?dmin(x,hi):lo;}
static inline int floor_int(double x){int k=(int)x;return k-(k>x);}
static inline int ceil_int(double x){return -floor_int(-x);}
static inline double limited(double x){return bound(x,-1000000,1000000);}
static inline double length2(double x,double y){
    double z=x*x+y*y;
    __asm__("sqrtsd %1,%0":"=x"(z):"x"(z));
    return z;
}
static inline Point pt(double x,double y){return (Point){limited(x),limited(y)};}
static inline Point map(Affine m,double x,double y){
    return pt(m.a*x+m.c*y+m.e,m.b*x+m.d*y+m.f);
}
static inline Affine concat(Affine a,Affine b){
    return (Affine){limited(a.a*b.a+a.c*b.b),limited(a.b*b.a+a.d*b.b),
                    limited(a.a*b.c+a.c*b.d),limited(a.b*b.c+a.d*b.d),
                    limited(a.a*b.e+a.c*b.f+a.e),limited(a.b*b.e+a.d*b.f+a.f)};
}
static inline Affine translate(Affine a,double x,double y){
    Point p=map(a,x,y);a.e=p.x;a.f=p.y;return a;
}
static inline Bounds crop(Bounds a,Bounds b){
    return (Bounds){max(a.left,b.left),max(a.top,b.top),min(a.right,b.right),min(a.bottom,b.bottom)};
}
static inline bool empty(Bounds r){return r.left>=r.right||r.top>=r.bottom;}
static inline u32 channel(double d){return (u32)(bound(d,0,1)*255+.5);}
static inline u32 pigment(double r,double g,double b){return (channel(r)<<16)|(channel(g)<<8)|channel(b);}
static inline u32 interpolate(u32 a,u32 b,u32 t){
    return ((((a&0xff00ff)*(256-t)+(b&0xff00ff)*t)&0xff00ff00)|
            (((a&0xff00)*(256-t)+(b&0xff00)*t)&0xff0000))>>8;
}
static inline void mark(Canvas *c,int x,int y,Ink ink,u32 coverage){
    u32 alpha=(ink.alpha*coverage+128)>>8;
    Mask *mask=&c->g.mask;
    if(mask->a)alpha=(alpha*mask->a[(y-mask->rect.top)*mask->stride+x-mask->rect.left]+127)/255;
    u32 *pixel=c->pixels+y*c->width+x;
    *pixel=alpha>=255?ink.rgb:interpolate(*pixel,ink.rgb,alpha);
}
void vertex(Canvas *c,Point p,bool move);
void close_path(Canvas *c);
void cubic(Canvas *c,Point u,Point v,Point end);
void render_path(Canvas *c,bool fill,bool even,bool stroke);
bool draw_letter(Canvas *c,int glyph,const Typeface *font,Affine matrix);
void draw_image(Canvas *c,Token object);
FontFace *face(Canvas *c,Token resources,Token key);
void write_string(Canvas *c,Token text);
void run_graphics(Canvas *c,Token resources,Scan *program);
