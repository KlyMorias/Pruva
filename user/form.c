/* Form: a small standalone Pruva SDK example. A 3D tube is lofted along
 * one of three paths. Vertices are transformed in user space, projected
 * with perspective, and rasterized with a private 16-bit depth buffer.
 * No application-specific rendering is implemented by the kernel. */
#include "draw.h"

typedef struct {float x,y,z;} V;
typedef struct {int x,y,z;Color color;} Projected;
enum {N=136,M=16,W=390,H=306,OY=27};
static uint16_t depth[H][W];
static Projected mesh[N][M];
static int model,material,px,py;
static bool wire,paused,drag;
static float rx,ry,zoom;
static float c1,s1,c2,s2;
static const float tau=6.28318530718f;
static uint64_t message_end;
static const char *message;
typedef struct {
    uint8_t version,model,material,wire;
    float rx,ry,zoom;
} Viewpoint;
static void restore(void){
    if(pruva->saved_bytes!=sizeof(Viewpoint))return;
    const Viewpoint *v=(const Viewpoint*)pruva_record;
    if(v->version!=1||v->model>2||v->material>2||v->wire>1||
       !(v->zoom>=240&&v->zoom<=730&&v->rx>=-tau&&v->rx<=tau&&v->ry>=-tau&&v->ry<=tau))return;
    model=v->model;material=v->material;wire=v->wire;
    rx=v->rx;ry=v->ry;zoom=v->zoom;paused=true;
}
static void save(void){
    if(pruva->store_capacity<sizeof(Viewpoint))return;
    Viewpoint *v=(Viewpoint*)pruva_record;
    *v=(Viewpoint){1,model,material,wire,rx,ry,zoom};
    unsigned result=save_record(sizeof *v);
    message=result==PVA_SAVE_QUEUED?"Görünüm kaydedildi":
        result==PVA_SAVE_MEMORY?"Görünüm bu oturumda saklanacak":
        result==PVA_SAVE_BUSY?"Bir saniye sonra tekrar kaydet":"Kayıt başarısız";
    message_end=pruva->ms+2300;
}

static V add(V a,V b){return (V){a.x+b.x,a.y+b.y,a.z+b.z};}
static V sub(V a,V b){return (V){a.x-b.x,a.y-b.y,a.z-b.z};}
static V scale(V a,float b){return (V){a.x*b,a.y*b,a.z*b};}
static float inner(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
static V cross(V a,V b){return (V){a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
static V unit(V a){return scale(a,1/root(inner(a,a)+1.0e-9f));}
static V rotate(V a){
    float x=a.x*c2+a.z*s2,z=a.z*c2-a.x*s2;
    return (V){x,a.y*c1-z*s1,z*c1+a.y*s1};
}
static V path(float t){
    if(model==0){
        float a=1.30f+.53f*cosine(3*t);
        return (V){a*cosine(2*t),a*sine(2*t),.63f*sine(3*t)};
    }
    if(model==1)return (V){1.46f*cosine(t),1.46f*sine(t),.52f*sine(t*5)};
    return (V){.81f*cosine(4*t),.81f*sine(4*t),2.96f*t/tau-1.48f};
}
static Color shade(V n){
    static const Color tone[]={0x61b8dc,0xc1cbd5,0xcd945a};
    float light=-.45f*n.x-.62f*n.y+.65f*n.z;
    float h=-.26f*n.x-.36f*n.y+.896f*n.z;
    float shine=h>0?h*h:0;
    for(int i=0;i<4;i++)shine*=shine;
    Color base=mix(0x0b1735,tone[material],(int)(119+136*light));
    float edge=1-n.z;
    return mix(base,0xf3fcff,(int)(shine*234+edge*edge*111));
}
static void vertices(void){
    c1=cosine(rx);s1=sine(rx);c2=cosine(ry);s2=sine(ry);
    for(int k=0;k<N;k++){
        float t=tau*k/(model==2?N-1:N);
        V center=rotate(path(t));
        V tangent=unit(sub(path(t+.001f),path(t-.001f)));
        V p=unit(cross(tangent,(V){0,0,1})),q=unit(cross(p,tangent));
        p=rotate(p);q=rotate(q);
        for(int j=0;j<M;j++){
            float u=tau*j/M;
            V n=add(scale(p,cosine(u)),scale(q,sine(u)));
            V v=add(center,scale(n,model==0?.27f:model==1?.25f:.21f));
            float d=1/(7-v.z);
            mesh[k][j]=(Projected){(int)(195+v.x*zoom*d),(int)(H/2+v.y*zoom*d),(int)(60000*d),shade(n)};
        }
    }
}
static void tri(Projected a,Projected b,Projected c){
    int ax=b.x-a.x,ay=b.y-a.y,bx=c.x-a.x,by=c.y-a.y;
    int area=ax*by-bx*ay;
    if(!area)return;
    if(area<0){ax=-ax;ay=-ay;bx=-bx;by=-by;area=-area;}
    int x0=max(0,min(a.x,min(b.x,c.x))),x1=min(W-1,max(a.x,max(b.x,c.x)));
    int y0=max(0,min(a.y,min(b.y,c.y))),y1=min(H-1,max(a.y,max(b.y,c.y)));
    for(int y=y0;y<=y1;y++){
        int u=(x0-a.x)*by-(y-a.y)*bx,v=ax*(y-a.y)-ay*(x0-a.x);
        for(int x=x0;x<=x1;x++,u+=by,v-=ay){
            int w=area-u-v;
            if((u|v|w)<0)continue;
            int z=(w*a.z+u*b.z+v*c.z)/area;
            if(z<=depth[y][x])continue;
            depth[y][x]=z;
            Color color=mix(mix(a.color,b.color,u*256/max(1,u+w)),c.color,v*256/area);
            if(wire)color=min(w,min(u,v))*11<area?0x80c6e8:0x182a3c;
            pixel(x,y+OY,color);
        }
    }
}
static void render(void){
    view->count=0;
    rect(0,0,640,360,0x0d1520);
    rect(390,0,250,360,0x151f2d);
    for(int y=0;y<H;y++){
        for(int x=0;x<W;x++)depth[y][x]=0;
        if(y%17==0)for(int x=8;x<W;x+=17)pixel(x,y+OY,0x304253);
    }
    vertices();
    for(int i=0;i<(model==2?N-1:N);i++)for(int j=0;j<M;j++){
        int k=(i+1)%N,l=(j+1)%M;
        tri(mesh[i][j],mesh[k][j],mesh[k][l]);
        tri(mesh[i][j],mesh[i][l],mesh[k][l]);
    }
    label(15,15,1,0,0xa7b9ce,"FORM     /     3B YÜZEY");
    label(375,15,0,2,0x90bbd0,wire?"Tel kafes":"Katı");
    label(195,344,0,1,0xa9b5c8,pruva->ms<message_end?message:"Sürükle   ·   Tekerlekle yaklaş   ·   Ctrl + S   Kaydet");
    label(412,29,4,0,0xf1f6fa,"Model");
    const char *forms[]={"Üçlü düğüm","Dalgalı halka","Helis"};
    for(int k=0;k<3;k++){
        int y=53+37*k;
        pill(409,y,211,31,6,model==k?0x294862:0x1c2a3b);
        char digit[4];number(digit,k+1);
        label(426,y+16,1,0,0x9ab7cb,digit);
        label(452,y+16,1,0,model==k?0xffffff:0xc5d0dd,forms[k]);
    }
    label(412,186,1,0,0x9bafc5,"Yüz sayısı");
    label(615,186,2,2,0xfafcff,model==2?"4.320":"4.352");
    rect(412,206,202,1,0x314051);
    const char *c[]={"Mavi","Çelik","Bakır"};
    const char *titles[]={paused?"Döndür":"Duraklat",wire?"Katı yüzey":"Tel kafes",c[material],"Sıfırla"};
    const char *keys[]={"Boşluk","T","C","R"};
    for(int i=0;i<4;i++){
        int y=230+33*i;
        label(412,y,1,0,0xe1eaf6,titles[i]);
        pill(556,y-12,59,24,5,0x27374b);
        label(585,y,0,1,0xb3c3d6,keys[i]);
    }
}
static void reset(void){rx=model==2?1.13f:.48f;ry=-.48f;zoom=423;}
void pruva_main(void){
    reset();
    paused=pruva->reduced_motion;restore();
    uint64_t last=pruva->ms;
    for(;;){
        int key=pruva->key;
        int x=pruva->x,y=pruva->y;
        if(pruva->pressed&1){
            if(x<W){drag=true;px=x;py=y;paused=true;}
            else if(x>=409&&x<620&&y>=53&&y<164)key=30+(y-53)/37;
            else if(x>=409&&x<620&&y>=215&&y<347){
                static const int ids[]={44,23,6,21};
                key=ids[(y-215)/33];
            }
        }
        if(!(pruva->buttons&1))drag=false;
        if(drag){ry+=(x-px)*.012f;rx-=(y-py)*.012f;px=x;py=y;}
        if(key>=30&&key<=32){model=key-30;reset();}
        if(key==44)paused=!paused;
        if(key==23)wire=!wire;
        if(key==6)material=(material+1)%3;
        if(key==21)reset();
        if(key==79||key==80)ry+=key==79?.18f:-.18f;
        if(key==81||key==82)rx+=key==81?.18f:-.18f;
        zoom=clamp((int)zoom-27*pruva->scroll,240,730);
        uint64_t now=pruva->ms;
        if(!paused)ry+=min(130,(int)(now-last))*.00049f;
        if(ry>tau||ry< -tau)ry-=(int)(ry/tau)*tau;
        if(rx>tau||rx< -tau)rx-=(int)(rx/tau)*tau;
        last=now;
        if(key==22&&(pruva->mods&PVA_CONTROL))save();
        render();
        present_frame(paused&&!drag?350:34);
    }
}
