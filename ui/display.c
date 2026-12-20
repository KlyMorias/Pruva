/* Pixel-centred scaling from the logical desktop to the firmware framebuffer.
 * Sub-pixel weights are computed once per output mode. Small dirty rectangles
 * include one bilinear tap on each side so the cursor never leaves a trail. */
#include "gfx.h"
#include "parallel.h"

typedef struct {u16 first,last,weight;} Axis;
static Axis xs[3840],ys[2400];
int minimum_scale(void){return display_minimum(boot->width,boot->height);}
int maximum_scale(void){
    return min(200,min(boot->width*100/800,boot->height*100/600)/25*25);
}
static void axis(Axis *m,int physical,int logical){
    for(int i=0;i<physical;i++){
        int p=((i*2+1)*(i64)logical*128+physical/2)/physical-128;
        p=clamp(p,0,(logical-1)*256);
        m[i]=(Axis){p>>8,min((p>>8)+1,logical-1),p&255};
    }
}
void display_map(void){
    if(screen_scale==100)return;
    axis(xs,boot->width,sw);axis(ys,boot->height,sh);
}
static inline Color output(Color s,int light,bool rgb){
    u32 v=light==256?s:mix(0,s,light);
    return rgb?((v>>16)|((v&255)<<16)|(v&0xff00)):v;
}
typedef struct {
    Rect rect;
    int x0,x1;
    bool double_size;
} DisplayJob;
static void present_lines(void *arg,int start,int end){
    const DisplayJob *job=arg;
    Rect r=job->rect;
    Color *fb=(Color*)boot->framebuffer;
    int light=clamp(screen_light,20,100)*256/100;
    bool rgb=boot->rgb;
    if(screen_scale==100){
        for(int y=start;y<end;y++){
            Color *d=fb+y*boot->pitch+r.x,*s=pixels+y*sw+r.x;
            if(!rgb&&light==256)memcpy(d,s,r.w*4);
            else for(int i=0;i<r.w;i++)d[i]=output(s[i],light,rgb);
        }
    }else if(job->double_size){
        /* Native 2x means a sharp, exact 2 by 2 pixel for every texel. */
        for(int y=start;y<end;y++){
            Color *s=pixels+y*sw;
            Color *d=fb+2*y*boot->pitch,*e=d+boot->pitch;
            for(int x=r.x;x<right(r);x++){
                Color v=output(s[x],light,rgb);
                d[2*x]=d[2*x+1]=e[2*x]=e[2*x+1]=v;
            }
        }
    }else{
        Color row[2560];
        int x0=job->x0,x1=job->x1;
        for(int y=start;y<end;y++){
            Color *d=fb+y*boot->pitch;
            const Color *a=pixels+ys[y].first*sw,*b=pixels+ys[y].last*sw;
            int v=ys[y].weight;
            if(v){
                for(int x=xs[x0].first;x<=xs[x1-1].last;x++)row[x]=mix(a[x],b[x],v);
                a=row;
            }
            for(int x=x0;x<x1;x++){
                const Axis q=xs[x];
                Color c=q.weight?mix(a[q.first],a[q.last],q.weight):a[q.first];
                d[x]=output(c,light,rgb);
            }
        }
    }
    __asm__ volatile("sfence":::"memory");
}
void present(Rect r){
    r=intersect(r,SCREEN);if(!r.w||!r.h)return;
    int w=boot->width,h=boot->height;
    bool twice=w==sw*2&&h==sh*2;
    DisplayJob job={.rect=r,.x0=r.x,.x1=right(r),.double_size=twice};
    int y0=r.y,y1=bottom(r);
    if(screen_scale!=100&&!twice){
        job.x0=max(0,r.x-1)*w/sw;
        job.x1=min(w,((right(r)+1)*w+sw-1)/sw);
        y0=max(0,r.y-1)*h/sh;
        y1=min(h,((bottom(r)+1)*h+sh-1)/sh);
    }
    /* Split after applying interpolation margins. Even the two edge
     * scanlines of a partial repaint have exactly one owner. */
    parallel_rows(&job,y0,y1,max(16,128000/max(1,job.x1-job.x0)),present_lines);
}
