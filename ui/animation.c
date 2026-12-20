/* Damage tracking for a foreground program drawing into a stable viewport.
 * Save what is under the app once. Keep hit targets from the full frame.
 * Anything that moves a control, opens a panel or changes focus invalidates
 * the saved view and uses the ordinary back-to-front compositor. */
#include "desktop.h"
static struct {
    int app;
    Rect r;
    Color *paper;
    u32 capacity;
    bool available,pending;
} layer;
bool repainting;
void animation_begin(void){
    layer.available=layer.pending=false;
}
void animation_end(void){
    if(!layer.available&&layer.paper){
        page_release(layer.paper);layer.paper=NULL;layer.capacity=0;
    }
}
void animation_backdrop(int app,Rect r){
    if(app!=APP_VIDEO&&app!=APP_SAND&&app!=APP_ORBIT&&app!=APP_STUDIO)return;
    if(app==APP_VIDEO)r=box(r.x+9,r.y+51,r.w-18,r.h-65);
    if(r.w<=0||r.h<=0||r.x<0||r.y<0||right(r)>sw||bottom(r)>sh)return;
    u32 bytes=r.w*r.h*4;
    if(bytes>layer.capacity){
        if(layer.paper)page_release(layer.paper);
        layer.capacity=align_up(bytes,65536);
        layer.paper=page_acquire(layer.capacity);
        if(!layer.paper){layer.capacity=0;return;}
    }
    for(int y=0;y<r.h;y++)
        memcpy(layer.paper+y*r.w,pixels+(r.y+y)*sw+r.x,r.w*4);
    layer.r=r;layer.app=app;layer.available=true;
}
void animation_request(int app){
    if(layer.available&&layer.app==app)layer.pending=true;
    else dirty=true;
}
bool animation_present(void){
    if(!layer.pending||dirty)return false;
    layer.pending=false;
    int a=layer.app;
    Rect r=layer.r;
    if(!layer.available||foreground()!=a||!desktop_exposed(r)){
        dirty=true;return false;
    }
    int old=owner;owner=a;clip=r;repainting=true;
    for(int y=0;y<r.h;y++)
        memcpy(pixels+(r.y+y)*sw+r.x,layer.paper+y*r.w,r.w*4);
    app_draw(a,content(a));
    if(a!=APP_VIDEO){
        Window *w=windows+a;
        border(w->frame,w->maximized?13:21,WHITE,th.dark?44:106);
    }
    repainting=false;clip=SCREEN;owner=old;
    present(r);frame_count++;return true;
}
