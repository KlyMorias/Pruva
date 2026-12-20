#include "gfx.h"
#include "parallel.h"
#include "input.h"
#include "png.h"
#include "inflate.h"
typedef struct {u32 type,w,h,off,size,plain;} Art;
typedef struct {u32 ch,off;u16 w,h;i16 left,top;u16 step,zero;} Glyph;
typedef struct {u16 size,count,cap,pad;Glyph glyphs[];} Font;
static const u8 *objects[ASSET_COUNT];
static Color *image_cache;
static int image_id=-1;
static const Art *index_table;
static const Glyph *ascii[ASSET_COUNT][95];
int sw,sh;
Rect clip;
Color *pixels,*wall;
int screen_light=100,screen_scale=100,cursor_size=27;
static Color *blur[3];
static int bw,bh;
static int last_wall=-1;
static int last_px=-100,last_py=-100,last_side;

static const u8 *asset(int i){return objects[i];}
const u8 *font_binary(int i,size_t *bytes){
    if(i<0||i>=ASSET_COUNT||index_table[i].type!=7){*bytes=0;return NULL;}
    *bytes=index_table[i].plain;
    return asset(i);
}
const u8 *user_manual(size_t *bytes){
    *bytes=index_table[A_MANUAL].size;
    return asset(A_MANUAL);
}
const u8 *demo_clip(size_t *bytes){
    *bytes=index_table[A_UFUK].size;
    return asset(A_UFUK);
}
const u8 *demo_wave(size_t *bytes){
    *bytes=index_table[A_KIYI].size;
    return asset(A_KIYI);
}
const void *application_package(int id,size_t *n){
    *n=0;
    if(id<0||id>=ASSET_COUNT||index_table[id].type!=4)return NULL;
    *n=index_table[id].plain;
    return asset(id);
}
void gfx_init(const u8 *pack,int bytes){
    if(bytes<8+ASSET_COUNT*(int)sizeof(Art)||*(const u32*)pack!=0x32524150||((const u32*)pack)[1]!=ASSET_COUNT)panic("Gorsel paket");
    index_table=(const Art*)(pack+8);
    u32 max_picture=0,total=0;
    for(int i=0;i<ASSET_COUNT;i++){
        const Art *a=index_table+i;
        if(a->off>(u32)bytes||a->size>(u32)bytes-a->off||(a->off&3)||
           a->size>a->plain||a->plain>MAX_PAYLOAD||!a->plain)panic("Gorsel dizini");
        objects[i]=pack+a->off;
        if(a->size!=a->plain){
            if(a->plain>(10u<<20)-total)panic("Paket boyutu");
            total+=a->plain;
            u8 *decoded=alloc(a->plain,16);
            if(!inflate_raw(objects[i],a->size,decoded,a->plain))panic("Gorsel kodlama");
            objects[i]=decoded;
        }
        if(a->type==1){
            if(a->w<4||a->h<4||a->w>4096||a->h>4096||a->w*a->h>(2u<<20)||
               a->plain<=((a->w+3)/4)*((a->h+3)/4)*4)panic("Resim boyutu");
            max_picture=max(max_picture,a->w*a->h);
        }
        if(a->type==2&&(!a->w||a->w>2048||a->h!=a->w||a->plain!=a->w*a->h*4))panic("Simge boyutu");
        if(a->type!=3)continue;
        const Font *f=(const Font*)asset(i);
        if(a->plain<sizeof *f||f->count>(a->plain-sizeof *f)/sizeof(Glyph))panic("Yazi tipi");
        for(int j=0;j<f->count;j++){
            const Glyph *g=&f->glyphs[j];
            if(g->off>a->plain||(u32)g->w*g->h>a->plain-g->off)panic("Gecersiz karakter");
            if(g->ch>=32&&g->ch<127)ascii[i][g->ch-32]=g;
        }
    }
    image_id=-1;
    image_cache=alloc(max_picture*4,64);
    screen_scale=minimum_scale();
    if(!screen_scale)panic("Gecersiz ekran modu");
    sw=boot->width*100/screen_scale;sh=boot->height*100/screen_scale;clip=SCREEN;
    display_map();
    pixels=alloc(sw*sh*4,64);wall=alloc(sw*sh*4,64);
    bw=(sw+3)/4;bh=(sh+3)/4;
    for(int i=0;i<3;i++)blur[i]=alloc(bw*bh*4,64);
}
static inline void blend(Color *d,Color c,int a){*d=a>=255?c:mix(*d,c,a);}
static void span(Color *d,int n,Color c,int a) {
    if(n<=0||a<=0)return;
    if(a>=255){
        /* The register-only fill is also fast under QEMU TCG. */
        size_t count=n;
        __asm__ volatile("rep stosl":"+D"(d),"+c"(count):"a"(c):"memory");
    }else for(int i=0;i<n;i++)d[i]=mix(d[i],c,a);
}
void fill(Rect r,Color c,int a){
    r=intersect(clip,r);if(!r.w||a<=0)return;
    for(int y=r.y;y<bottom(r);y++)span(pixels+y*sw+r.x,r.w,c,a);
}
/* A scanline's inset from the edge of an antialiased rounded corner,
 * in 24.8 fixed point. Radius is limited to half the smaller dimension. */
static int corner(Rect r,int rad,int y){
    int v=rad-min(y-r.y,bottom(r)-y-1);
    if(v<=0)return 0;
    float f=v-.5f;
    return (int)((rad-rootf((float)(rad*rad)-f*f))*256+.5f);
}
static inline int radius(Rect r,int d){return min(d,min(r.w,r.h)/2);}
static void band(Rect r,int rad,int y,Color col,int alpha,int edge){
    int f=corner(r,rad,y),l=r.x+(f>>8),h=right(r)-(f>>8);
    int left=max(l,clip.x),rightmost=min(h,right(clip));
    if(left>=rightmost)return;
    int a=(alpha*(256-(f&255))+128)>>8;
    Color *p=pixels+y*sw;
    if(left==l){blend(p+left,col,a);left++;}
    if(rightmost==h&&left<rightmost){--rightmost;blend(p+rightmost,col,a);}
    if(edge){
        int extra=alpha-a;
        if(extra>0 && left<rightmost){
            if(left==l+1)blend(p+left,col,extra);
            if(rightmost==h-1)blend(p+rightmost-1,col,extra);
        }
    }else span(p+left,rightmost-left,col,alpha);
}
void rounded(Rect r,int rad,Color c,int a){
    if(a<=0||r.w<=0||r.h<=0)return;
    rad=radius(r,rad);if(rad<=0){fill(r,c,a);return;}
    Rect q=intersect(r,clip);if(q.w<=0)return;
    for(int y=q.y;y<bottom(q);y++){
        if(y>=r.y+rad && y<bottom(r)-rad)span(pixels+y*sw+q.x,q.w,c,a);
        else band(r,rad,y,c,a,0);
    }
}
void gradient(Rect r,int rad,Color t,Color b){
    if(r.w<=0||r.h<=0)return;
    rad=radius(r,rad);Rect q=intersect(r,clip);if(!q.w)return;
    for(int y=q.y;y<bottom(q);y++)band(r,rad,y,mix(t,b,256*(y-r.y)/max(1,r.h-1)),255,0);
}
void border(Rect r,int rad,Color c,int a){
    if(a<=0||r.w<=0||r.h<=0)return;
    rad=radius(r,rad);
    Rect q=intersect(r,clip);if(!q.w)return;
    for(int y=q.y;y<bottom(q);y++){
        if(y==r.y||y==bottom(r)-1){band(r,rad,y,c,a,0);continue;}
        int outer=corner(r,rad,y),inner=256+corner(inset(r,1),max(0,rad-1),y);
        for(int v=outer>>8;v<(inner+255)>>8;v++){
            int amount=min(256*v+256,inner)-max(256*v,outer);
            int left=r.x+v,rt=right(r)-1-v,alpha=(a*amount+128)>>8;
            if(left>=q.x&&left<right(q))blend(pixels+y*sw+left,c,alpha);
            if(rt>=q.x&&rt<right(q)&&rt!=left)blend(pixels+y*sw+rt,c,alpha);
        }
    }
}
void circle(int x,int y,int rad,Color c,int a){rounded(box(x-rad,y-rad,2*rad,2*rad),rad,c,a);}
void segment(int x1,int y1,int x2,int y2,int width,Color c){
    int n=max(abs_i(x1-x2),abs_i(y1-y2));
    if(!n)n=1;
    for(int i=0;i<=n;i++){
        int x=x1+(x2-x1)*i/n,y=y1+(y2-y1)*i/n;
        if(width<=1){if(inside(clip,x,y))pixels[y*sw+x]=c;}
        else circle(x,y,width/2,c,255);
    }
}
void shadow(Rect r,int rad,int depth,int opacity){
    if(!depth||!opacity||r.w<=0||r.h<=0)return;
    rad=radius(r,rad);Rect b=offset(r,0,depth/4);
    Rect q=intersect(clip,inset(b,-depth));
    int lx=b.x+rad,hx=right(b)-rad-1,ly=b.y+rad,hy=bottom(b)-rad-1;
    int maxd=(depth+rad)*(depth+rad);
    for(int y=q.y;y<bottom(q);y++){
        int dy=max(0,max(ly-y,y-hy)),skip=0;
        if(y>=r.y&&y<bottom(r))skip=1;
        for(int x=q.x;x<right(q);x++){
            if(skip && x>=lx && x<=hx){x=hx;continue;}
            int dx=max(0,max(lx-x,x-hx)),s=dx*dx+dy*dy;
            if(s>=maxd)continue;
            int t=max(0,(int)rootf((float)s)-rad);
            int a=opacity*(depth-t)*(depth-t)/(depth*depth);
            pixels[y*sw+x]=mix(pixels[y*sw+x],0x020c2c,a);
        }
    }
}
/* Two separable box blurs on a reduced backing surface. The surface is
 * sampled from the scene at composition time so objects show through glass. */
static void soften(int w,int h,int stride,int r){
    int norm=65536/(2*r+1);
    for(int pass=0;pass<2;pass++){
        int n=pass?h:w,lines=pass?w:h,step=pass?stride:1;
        for(int i=0;i<lines;i++){
            int off=pass?i:i*stride;
            Color *s=blur[pass]+off,*d=blur[1-pass]+off;
            int red=0,green=0,blue=0;
            for(int x=-r;x<=r;x++){
                Color p=s[clamp(x,0,n-1)*step];red+=p>>16;green+=(p>>8)&255;blue+=p&255;
            }
            for(int x=0;x<n;x++){
                d[x*step]=((red*norm>>16)<<16)|((green*norm>>16)<<8)|(blue*norm>>16);
                Color a=s[max(0,x-r)*step],b=s[min(n-1,x+r+1)*step];
                red+=(int)(b>>16)-(int)(a>>16);green+=((b>>8)&255)-((a>>8)&255);blue+=(b&255)-(a&255);
            }
        }
    }
}
/* Quarter-resolution backdrop with a second, sharper optical layer for
 * the turned edge. Sampling is done before any part of the surface is
 * painted. This keeps windows and wallpaper visible through the lens
 * without recursive reads of its own highlight. */
int glass_finish;
static inline Color chroma(Color c){
    int r=c>>16,g=(c>>8)&255,b=c&255;
    int y=(r*54+g*183+b*19)>>8;
    return (clamp(r+((r-y)>>2),0,255)<<16)|
           (clamp(g+((g-y)>>2),0,255)<<8)|clamp(b+((b-y)>>2),0,255);
}
static inline Color glass_sample(const Color *s,int w,int h,int x,int y){
    x=clamp(x,0,(w-1)*4);y=clamp(y,0,(h-1)*4);
    int u=x/4,v=y/4;
    const Color *a=s+v*bw+u;
    int dx=u+1<w,dy=v+1<h?bw:0;
    int fx=(x&3)*64,fy=(y&3)*64;
    return mix(mix(a[0],a[dx],fx),mix(a[dy],a[dy+dx],fx),fy);
}
static inline int rim_light(int round,int d,int band,int nx,int ny){
    /* A large softbox at the upper left, a weaker one opposite.
     * d is distance to the silhouette in 1/256 px. */
    int key=clamp((-nx-ny)*180/362,0,180);
    int bounce=clamp((nx+ny)*108/362,0,108);
    int spec=clamp(25+key+bounce,25,232);
    /* Integrate a one-pixel glint over a sub-pixel silhouette. A
     * threshold here produces a stair-step along diagonal edges. */
    if(d<460){
        int spread=clamp(430-d,0,280);
        return spec*(spread+min(4,round)*5)/300;
    }
    int inner=band-(d>>8);
    int glint=abs_i(nx+ny);
    return clamp((inner*(glint+60))/(max(1,band)*32),0,18);
}
void glass_surface(Rect r,int rad,Color c,int alpha,int finish){
    Rect q=intersect(clip,r);
    if(!q.w||!q.h)return;
    rad=max(0,radius(r,rad));
    if(finish==GLASS_SOLID){
        rounded(r,rad,c,255);
        if(rad)border(r,rad,0x9ea9b5,80);
        return;
    }
    bool frost=finish==GLASS_FROST;
    int band=rad?clamp(rad/2,3,15):6;
    bool miniature=r.w<112&&r.h<112&&r.w==r.h;
    if(frost&&!miniature)alpha+=((255-alpha)*9)>>4;
    alpha=clamp(alpha,0,255);
    int pad=miniature?4:20;
    Rect b=intersect(inset(q,-pad),SCREEN);
    int w=(b.w+3)/4,h=(b.h+3)/4;
    for(int y=0;y<h;y++){
        const Color *a=pixels+(b.y+y*4)*sw+b.x,*d=a;
        if(y*4+2<b.h)d+=sw*2;
        for(int x=0;x<w;x++){
            int k=x*4,j=k+2<b.w?k+2:k;
            Color avg=mix(mix(a[k],a[j],128),mix(d[k],d[j],128),128);
            blur[2][y*bw+x]=avg;
            blur[0][y*bw+x]=chroma(avg);
        }
    }
    if(miniature)soften(w,h,bw,1);
    else{
        soften(w,h,bw,frost?6:3);
        soften(w,h,bw,frost?5:2);
    }
    bool low_key=((c>>8)&255)<118;
    bool bar=r.h<=105&&r.w>r.h*3;
    for(int y=0;y<h;y++){
        int v=clamp((b.y+y*4-r.y)*256/r.h,0,256);
        int a=clamp(alpha+6-v*12/256,0,255);
        int fresnel=(256-v)*(256-v);
        for(int x=0;x<w;x++){
            int u=clamp((b.x+x*4-r.x)*256/r.w,0,256);
            int diagonal=clamp(184-abs_i(2*u+v-130),0,184);
            int fill=0;
            if(miniature){
                /* A reflected stripe over a transparent shell gives a
                 * separate silhouette even on a near-black desktop. */
                fill=8+fresnel/2270+diagonal*diagonal/1024+
                     max(0,v-194)/4;
            }else if(bar){
                fill=(rad?6:1)+fresnel/(rad?3700:8200)+diagonal*diagonal/(rad?4500:8200);
            }else if(rad){
                /* A broader reflection on floating sheets. It changes
                 * across the surface even above near-black backgrounds. */
                int glint=max(0,110-abs_i(u+v-45));
                fill=(low_key?2:5)+fresnel/5600+glint*glint/660;
                if(low_key&&a<145)fill+=diagonal*diagonal/2800;
            }
            if(frost)fill/=2;
            Color *pixel=blur[0]+y*bw+x;
            Color tint=c;
            if(!low_key&&!frost&&!miniature){
                /* Keep the colour of the light source in the glass,
                 * instead of mixing a neutral grey over a dark backdrop. */
                int light=((*pixel>>16)*54+((*pixel>>8)&255)*183+(*pixel&255)*19)>>8;
                int sky=clamp(97-light,0,76);
                tint=mix(c,0xdcf0ff,sky);
                if(!bar)a=clamp(alpha+8-v*10/256+sky/4,0,255);
            }
            Color z=mix(*pixel,tint,a);
            if(low_key&&a>=100){
                int l=((z>>16)*54+((z>>8)&255)*183+(z&255)*19)>>8;
                if(l>100)z=mix(z,0x061321,clamp((l-100)*2,0,137));
            }
            *pixel=mix(z,0xebf9ff,fill);
        }
    }
    for(int y=q.y;y<bottom(q);y++){
        int f=corner(r,rad,y),l=r.x+(f>>8),end=right(r)-(f>>8);
        int sy=y-b.y,v=sy>>2,fy=(sy&3)*64;
        const Color *s=blur[0]+v*bw;
        if(fy&&v<h-1){
            for(int j=0;j<w;j++)blur[1][j]=mix(s[j],s[j+bw],fy);
            s=blur[1];
        }
        int dy=min(y-r.y,bottom(r)-y-1);
        int rd=rad>dy?rad-dy:0;
        int vy=y<cy(r)?-1:1;
        Color *p=pixels+y*sw;
        int start=max(l,q.x),stop=min(end,right(q));
        for(int x=start;x<stop;x++){
            int sx=x-b.x,u=sx>>2,fx=(sx&3)*64;
            Color z=fx&&u+1<w?mix(s[u],s[u+1],fx):s[u];
            int dx=min(x-r.x,right(r)-x-1);
            if((rad&&(dy<band||dx<band||(rd&&dx<rad)))||(!rad&&bottom(r)-y<=band)){
                int nx=0,ny=0,d;
                if(rd&&dx<rad){
                    int vx=(rad-dx)*2-1,vy2=rd*2-1;
                    float m=rootf((float)(vx*vx+vy2*vy2));
                    d=max(0,rad*256-(int)(m*128+.5f));
                    nx=(int)((x<cx(r)?-vx:vx)*256/m);
                    ny=(int)(vy*vy2*256/m);
                }else if(rad&&dx<dy){d=128+dx*256;nx=x<cx(r)?-256:256;}
                else{d=128+dy*256;ny=vy*256;}
                if(d<band*256){
                    int edge=band*256-d;
                    int slope=edge/band;
                    int bend=max(1,(slope*slope*(band+4))>>16);
                    int px=sx-nx*bend/256,py=sy-ny*bend/256;
                    z=glass_sample(blur[0],w,h,px,py);
                    int depth=frost?12:miniature?105:bar&&low_key?72:clamp(102-alpha/2,11,84);
                    Color refraction=glass_sample(blur[2],w,h,px,py);
                    z=mix(z,refraction,(depth*slope)>>8);
                    if(rad){
                        int lum=rim_light(rad,d,band,nx,ny);
                        if(d>=510&&d<830)z=mix(z,0x071220,miniature?11:3);
                        z=mix(z,ny>0?0xc8eeff:0xf6fdff,lum);
                    }else if(bottom(r)-y==1)z=mix(z,0xffffff,48);
                }
            }
            if(x==l||x==end-1)blend(p+x,z,255-(f&255));else p[x]=z;
        }
    }
}
void frosted(Rect r,int rad,Color c,int alpha){
    glass_surface(r,rad,c,alpha,glass_finish);
}
/* With a still or a film enlarged to the window, reuse the horizontally
 * interpolated scan lines. Two lines suffice. Integer taps and rounding
 * match mix(mix(...),mix(...),fy) at all scales, including the clip edge. */

static void vertical(Color *dst,const Color *a,const Color *b,u32 f,int n){
    if(!f||a==b){memcpy(dst,a,n*4);return;}
    typedef u16 Lanes __attribute__((vector_size(16),may_alias,aligned(1)));
    const Lanes mask={255,255,255,255,255,255,255,255};
    const Lanes green={255,0,255,0,255,0,255,0};
    for(;n>=4;n-=4,a+=4,b+=4,dst+=4){
        Lanes lo=*(const Lanes*)a,hi=*(const Lanes*)b;
        Lanes rgb=((lo&mask)*(u16)(256-f)+(hi&mask)*(u16)f)>>8;
        Lanes g=((lo>>8)*(u16)(256-f)+(hi>>8)*(u16)f)&(green<<8);
        *(Lanes*)dst=rgb|g;
    }
    for(int i=0;i<n;i++)dst[i]=mix(a[i],b[i],f);
}
typedef struct {
    Rect area,visible;
    const Color *src;
    int iw,ih,rad;
} BlitJob;
static void blit_rows(void *arg,int start,int end){
    const BlitJob *job=arg;
    Rect r=job->area,q=job->visible;
    const Color *src=job->src;
    int iw=job->iw,ih=job->ih,rad=job->rad;
    Color taps[2][2560];
    int scale=min((iw<<16)/r.w,(ih<<16)/r.h);
    int x0=((iw<<16)-r.w*scale)/2+(q.x-r.x)*scale,y0=((ih<<16)-r.h*scale)/2;
    int tags[2]={-1,-1};
    for(int y=start;y<end;y++){
        int off=corner(r,rad,y),l=r.x+(off>>8),h=right(r)-(off>>8);
        int v=y0+(y-r.y)*scale,sy=min(ih-1,v>>16),fy=(v>>8)&255;
        int next=min(sy+1,ih-1);
        for(int row=sy;row<=next;row++){
            int slot=row&1;
            if(tags[slot]==row)continue;
            tags[slot]=row;
            const Color *s=src+row*iw;
            Color *d=taps[slot];
            for(int i=0,u=x0;i<q.w;i++,u+=scale){
                int sx=min(iw-1,u>>16);
                d[i]=mix(s[sx],s[min(sx+1,iw-1)],(u>>8)&255);
            }
        }
        int first=max(l,q.x),last=min(h,right(q));
        if(first>=last)continue;
        Color *d=pixels+y*sw;
        const Color *a=taps[sy&1],*b=taps[next&1];
        if(first==l){
            int i=first-q.x;blend(d+first,mix(a[i],b[i],fy),255-(off&255));first++;
        }
        if(first<last&&last==h){
            last--;int i=last-q.x;blend(d+last,mix(a[i],b[i],fy),255-(off&255));
        }
        if(first<last)vertical(d+first,a+(first-q.x),b+(first-q.x),fy,last-first);
    }
}
static void raster(Rect r,int rad,const Color *src,int iw,int ih){
    Rect q=intersect(r,clip);
    if(!q.w||!q.h||q.w>2560)return;
    BlitJob job={r,q,src,iw,ih,radius(r,rad)};
    parallel_rows(&job,q.y,bottom(q),max(16,96000/q.w),blit_rows);
}
void picture(Rect r,int rad,int id){
    if(id<0||id>=ASSET_COUNT||index_table[id].type!=1)return;
    const Art *a=index_table+id;
    int w=(a->w+3)/4,h=(a->h+3)/4;
    if(r.w<=w&&r.h<=h){
        raster(r,rad,(const Color*)asset(id),w,h);
        return;
    }
    if(image_id!=id){
        u32 prefix=w*h*4;
        image_id=-1;
        if(!png_scaled(asset(id)+prefix,a->plain-prefix,image_cache,a->w,a->h)){
            raster(r,rad,(const Color*)asset(id),w,h);
            return;
        }
        image_id=id;
    }
    raster(r,rad,image_cache,a->w,a->h);
}
void blit_image(Rect r,const Color *s,int w,int h,int rad){if(s&&w>0&&h>0)raster(r,rad,s,w,h);}
/* Layered ribbons in two colourways. Same coordinate system for the
 * miniature in Preferences and the full-screen rendering. */
static Color silk(int style,int u,int v){
    int a=u-168,b=u-664,c=u-885;
    int layer[4]={286+b*b/1280-u/3,354-a*a/1720+u/7,608-c*c/2390+u/10,782-b*b/2210};
    static const Color palette[2][10]={
        {0x562664,0xfc886c,0xfcc993,0xcf5074,0xffb898,0xbb2d60,0xfb7160,0x922866,0xa32867,0x32154e},
        {0x0d3854,0x47b59c,0xcefae7,0x34a9a5,0x77e8bb,0x168689,0x35bbbb,0x035577,0x176882,0x071c41}
    };
    const Color *p=palette[style==2?0:1];
    Color base=mix(p[0],p[1],clamp((v+u/3)/3,0,256));
    for(int i=0;i<4;i++){
        int d=v-layer[i];
        if(d< -88)continue;
        if(d<0)base=mix(base,p[9],(88+d)*(88+d)/114);
        else {
            int a=clamp(d/2+((i&1)?u:1024-u)/9,0,256);
            Color col=mix(p[2+i*2],p[3+i*2],a);
            if(d<40)col=mix(col,0xffffff,(40-d)*(40-d)/18);
            base=d<3?mix(base,col,86+56*d):col;
        }
    }
    return base;
}
void wallpaper_preview(Rect r,int index,int rad){
    if(index<3){picture(r,rad,index==0?W_PRUVA:index==1?W_GECE:W_EGE);return;}
    Rect q=intersect(r,clip);
    for(int y=q.y;y<bottom(q);y++){
        int edge=corner(r,rad,y),l=r.x+(edge>>8),h=right(r)-(edge>>8);
        for(int x=max(l,q.x);x<min(h,right(q));x++){
            Color c=silk(index,(x-r.x)*1024/r.w,(y-r.y)*1024/r.h);
            if(x==l||x==h-1)blend(pixels+y*sw+x,c,255-(edge&255));else pixels[y*sw+x]=c;
        }
    }
}
void set_wallpaper(int id){
    if(id==last_wall)return;
    last_wall=id;Rect prev=clip;clip=SCREEN;
    Color *back=pixels;pixels=wall;
    wallpaper_preview(SCREEN,id,0);
    pixels=back;clip=prev;
}
void custom_background(const Color *src,int w,int h){
    last_wall=-1;Rect prev=clip;clip=SCREEN;
    Color *back=pixels;pixels=wall;blit_image(SCREEN,src,w,h,0);pixels=back;clip=prev;
}
void background(void){clip=SCREEN;memcpy(pixels,wall,sw*sh*4);}
static inline Color sample(const Color *p,int xstep,int ystep,int u,int v){
    Color a=p[0],b=p[xstep],c=p[ystep],d=p[xstep+ystep];
    u32 alpha=(((a>>24)*(256-u)+(b>>24)*u)*(256-v)+((c>>24)*(256-u)+(d>>24)*u)*v)>>16;
    return mix(mix(a,b,u),mix(c,d,u),v)|(alpha<<24);
}
static void layer(int id,int x,int y,int size,Color tint,int opacity,bool colored,int tone){
    if(id<0||id>=ASSET_COUNT||index_table[id].type!=2||size<=0)return;
    int dim=index_table[id].w,step=(dim<<16)/size;
    const u32 *s=(const u32*)asset(id);
    Rect r=intersect(clip,box(x,y,size,size));
    for(int j=r.y;j<bottom(r);j++){
        int py=clamp((j-y)*step+step/2-32768,0,(dim-1)<<16),sy=py>>16;
        for(int i=r.x;i<right(r);i++){
            int px=clamp((i-x)*step+step/2-32768,0,(dim-1)<<16),sx=px>>16;
            const u32 *p=s+sy*dim+sx;
            u32 c=sample(p,sx==dim-1?0:1,sy==dim-1?0:dim,(px>>8)&255,(py>>8)&255);
            int a=((c>>24)*opacity+127)/255;
            if(!a)continue;
            Color ink=colored?tint:c&0xffffff;
            if(tone){
                if(abs_i(tone)==2)a=a*216/256;
                int value=(((c>>16)&255)*64+((c>>8)&255)*160+(c&255)*32)>>8;
                ink=tone>0?mix(0x203143,0xffffff,value):mix(0xe6eef7,0x142130,value);
            }
            blend(pixels+j*sw+i,ink,a);
        }
    }
}
void glyph_icon(int id,int x,int y,int size,Color tint,int opacity,bool colored){layer(id,x,y,size,tint,opacity,colored,0);}
void artwork(int id,int x,int y,int size,int tone){layer(id,x,y,size,0,255,false,tone);}
void icon(int id,int x,int y,int size){glyph_icon(id,x,y,size,0,255,false);}
void symbol(int id,int x,int y,int size,Color c){glyph_icon(id,x,y,size,c,255,true);}
static const Glyph *find_glyph(int font,u32 c){
    if(c>=32&&c<127)return ascii[font][c-32];
    const Font *f=(const Font*)asset(font);
    int l=0,h=f->count-1;
    while(l<=h) {
        int m=(l+h)/2;const Glyph *g=f->glyphs+m;
        if(g->ch==c)return g;
        if(g->ch<c)l=m+1;else h=m-1;
    }
    return ascii[font]['?'-32];
}
int twn(int font,const char *s,int bytes){
    int n=0;const char *p=s;
    while(*p&&p-s<bytes){u32 c=utf8_next(&p);const Glyph *g=find_glyph(font,c);if(g)n+=g->step;}
    return (n+32)>>6;
}
int tw(int font,const char *s){return twn(font,s,0x7fffffff);}
int font_size(int font){return ((const Font*)asset(font))->size;}
static void draw_string(Color *target,int pitch,Rect bounds,int x,int y,int font,Color color,const char *s,int bytes,bool italic){
    const u8 *base=asset(font);const Font *f=(const Font*)base;
    int pen=x*64;int baseline=y+(f->cap+1)/2;
    const char *begin=s;
    while(*s&&s-begin<bytes&&pen/64<right(bounds)){
        u32 c=utf8_next(&s);
        const Glyph *g=find_glyph(font,c);if(!g)continue;
        int left=((pen+32)>>6)+g->left,top=baseline+g->top;
        const u8 *glyph=base+g->off;
        Rect q=intersect(bounds,box(left-f->size,top,g->w+2*f->size,g->h));
        for(int j=q.y;j<bottom(q);j++){
            const u8 *p=glyph+(j-top)*g->w;
            int start=left+(italic?(baseline-j)/5:0);
            for(int i=max(q.x,start);i<min(right(q),start+g->w);i++){
                int a=p[i-start];if(a)blend(target+j*pitch+i,color,a);
            }
        }
        pen+=g->step;
    }
}
void text_to(Color *target,int pitch,Rect bounds,int x,int y,int font,Color color,const char *s){
    draw_string(target,pitch,bounds,x,y,font,color,s,0x7fffffff,false);
}
int glyph_step(int font,u32 code){
    const Glyph *g=find_glyph(font,code);
    return g?g->step:0;
}
void text_run(int x,int y,int font,Color color,const char *s,int bytes,bool italic){
    draw_string(pixels,sw,clip,x,y,font,color,s,bytes,italic);
}
void text(int x,int y,int font,Color color,const char *s){text_to(pixels,sw,clip,x,y,font,color,s);}
void center(int x,int y,int f,Color c,const char *s){text(x-tw(f,s)/2,y,f,c,s);}
void endtext(int x,int y,int f,Color c,const char *s){text(x-tw(f,s),y,f,c,s);}
void trunc_text(int x,int y,int width,int font,Color color,const char *s){
    if(tw(font,s)<=width){text(x,y,font,color,s);return;}
    char buf[320];int len=0;const char *p=s;
    width-=tw(font,"…");
    while(*p&&p-s<310){utf8_next(&p);if(twn(font,s,p-s)>width)break;len=p-s;}
    memcpy(buf,s,len);memcpy(buf+len,"…",4);text(x,y,font,color,buf);
}
int paragraph(int x,int y,int width,int font,Color c,int spacing,const char *s){
    char line[512];
    while(*s){
        const char *p=s,*last=NULL;int w=0;
        while(*p&&*p!='\n'&&p-s<505){
            if(*p==' ')last=p;
            const char *begin=p;
            const Glyph *g=find_glyph(font,utf8_next(&p));
            if(g)w+=g->step;
            if(w>width*64&&begin!=s){p=last&&last>s?last:begin;break;}
        }
        int len=p-s;memcpy(line,s,len);line[len]=0;
        text(x,y,font,c,line);y+=spacing;s=p;
        while(*s==' ')s++;
        if(*s=='\n')s++;
    }
    return y;
}
bool gfx_resize(int scale){
    scale=clamp(scale/25*25,minimum_scale(),maximum_scale());
    if(scale==screen_scale)return false;
    int w=boot->width*100/scale,h=boot->height*100/scale;
    pointer_x=clamp(pointer_x*w/sw,0,w-1);pointer_y=clamp(pointer_y*h/sh,0,h-1);
    sw=w;sh=h;screen_scale=scale;clip=SCREEN;
    last_px=last_py=-100;last_wall=-1;
    display_map();
    return true;
}
void present_cursor(bool full,bool cursor){
    clip=SCREEN;
    int size=clamp(cursor_size,27,54),side=size+2;
    int x=pointer_x-size/6,y=pointer_y-size/20;
    Rect area=intersect(SCREEN,box(x,y,side,side));
    if(!full&&last_px>-100)present(box(last_px,last_py,last_side,last_side));
    Color backup[56*56];
    if(cursor){
        for(int i=0;i<area.h;i++)memcpy(backup+i*side,pixels+(area.y+i)*sw+area.x,area.w*4);
        glyph_icon(I_CURSOR,x+1,y+2,size,0x07142d,75,true);
        icon(I_CURSOR,x,y,size);
    }
    present(full?SCREEN:area);
    if(cursor)for(int i=0;i<area.h;i++)memcpy(pixels+(area.y+i)*sw+area.x,backup+i*side,area.w*4);
    last_px=x;last_py=y;last_side=side;
}
