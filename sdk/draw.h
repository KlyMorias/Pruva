/* Tiny software canvas for the Pruva SDK. 0x00RRGGBB, 640 × 360.  Text
 * is sent separately so the compositor can keep glyphs sharp at any scale. */
#ifndef PRUVA_EXAMPLE_DRAW_H
#define PRUVA_EXAMPLE_DRAW_H
#include "pruva.h"

typedef unsigned Color;
static inline int min(int a,int b){return a<b?a:b;}
static inline int max(int a,int b){return a>b?a:b;}
static inline int clamp(int a,int lo,int hi){return min(hi,max(lo,a));}
static inline int abs_i(int a){return a<0?-a:a;}
static inline Color mix(Color a,Color b,int t){
    unsigned wb=(unsigned)clamp(t,0,256),wa=256-wb;
    return ((((a&0xff00ff)*wa+(b&0xff00ff)*wb)&0xff00ff00)|
            (((a&0xff00)*wa+(b&0xff00)*wb)&0xff0000))>>8;
}
static inline bool inside(int x,int y){return (unsigned)x<PVA_W&&(unsigned)y<PVA_H;}
static inline void pixel(int x,int y,Color c){
    if(inside(x,y))view->pixels[y][x]=c;
}
static inline void blend(int x,int y,Color c,int a){
    if(inside(x,y))view->pixels[y][x]=mix(view->pixels[y][x],c,a);
}
static inline void rect(int x,int y,int w,int h,Color c){
    for(int j=max(0,y);j<min(y+h,PVA_H);j++)
        for(int i=max(0,x);i<min(x+w,PVA_W);i++)view->pixels[j][i]=c;
}
static inline float root(float x){float q;__asm__("sqrtss %1,%0":"=x"(q):"x"(x));return q;}
static inline float sine(float x){
    float pi=3.141592654f;
    x-=((int)(x/(2*pi)))*2*pi;
    if(x>pi)x-=2*pi;
    if(x< -pi)x+=2*pi;
    if(x>pi/2)x=pi-x;
    if(x< -pi/2)x=-pi-x;
    float q=x*x;
    return x*(1-q*(.1666666667f-q*(.0083333333f-q*(.0001984127f-.0000027557f*q))));
}
static inline float cosine(float x){return sine(x+1.570796327f);}
static inline void dot(int cx,int cy,int r,Color c){
    for(int y=-r;y<=r;y++){
        int n=r*r-y*y;
        int half=(int)root((float)n);
        for(int i=-half;i<=half;i++){
            int a=n-i*i;
            blend(cx+i,cy+y,c,min(256,a*128/max(1,r)+115));
        }
    }
}
static inline void pill(int x,int y,int w,int h,int radius,Color c){
    int r=min(radius,min(w,h)/2);
    for(int j=0;j<h;j++){
        int d=max(0,r-1-min(j,h-1-j));
        int pad=r-(int)root((float)(r*r-d*d));
        rect(x+pad,y+j,w-2*pad,1,c);
    }
}
static inline uint32_t random_next(uint32_t *s){
    uint32_t x=*s;
    x^=x<<13;x^=x>>17;x^=x<<5;*s=x;return x;
}
static inline void number(char *out,int n){
    if(n<0){*out++='-';n=-n;}
    char temp[16];int k=0;
    do{temp[k++]='0'+n%10;n/=10;}while(n);
    while(k)*out++=temp[--k];
    *out=0;
}
static inline bool over(int x,int y,int w,int h){
    return pruva->x>=x&&pruva->y>=y&&pruva->x<x+w&&pruva->y<y+h;
}
#endif
