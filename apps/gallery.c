/* Cached aspect-correct image viewer. The source file remains immutable.
 * A thumbnail and a wallpaper never replace the camera original. */
#include "apps.h"
#include "picker.h"
#include "publish.h"
#include "canvas.h"
#include "jpeg.h"
#include "png.h"

enum { IMAGE=1,LIBRARY,EDIT,MAKE_WALL,PREVIOUS,NEXT,DRAW,ZOOM_IN,ZOOM_OUT,RESET,PAN,SHARE,PDF };
enum { F_BMP,F_PNG,F_JPG,THUMBS=48 };
typedef struct {const u8 *p;u32 n;int w,h,format;} Source;
typedef struct {
    int id,w,h,actual_w,actual_h,format;
    u32 revision;
    u64 seen;
    Color *pixels;
} View;
static View cache[THUMBS],active;
static u64 last_used,thumb_frame;
static int album_id=-1,album_scroll,album_count,album[FS_MAX];
static int pan_x,pan_y,zoom=100,start_x,start_y;
static Rect viewport,base;
static u64 last_click;
static const char *const formats[]={"BMP","PNG","JPEG"};

bool is_art(int id){
    Node *n=node(id);
    return n&&(n->type==NODE_PICTURE||n->type==NODE_WALL)&&!fs_child(FS_TRASH,id);
}
static bool source(int id,Source *s){
    if(!is_art(id)||node(id)->type!=NODE_PICTURE)return false;
    s->p=fs_data(id);s->n=node(id)->len;
    if(!s->p)return false;
    if(png_header(s->p,s->n)){
        s->format=F_PNG;
        return png_size(s->p,s->n,&s->w,&s->h);
    }
    if(jpeg_header(s->p,s->n)){
        JpegInfo info;
        if(!jpeg_size(s->p,s->n,&info))return false;
        s->w=info.width;s->h=info.height;s->format=F_JPG;return true;
    }
    if(!bitmap_valid(s->p,s->n))return false;
    const Bitmap *h=(const Bitmap*)s->p;
    s->w=h->w;s->h=abs_i(h->h);s->format=F_BMP;return true;
}
static bool scale(const Source *src,Color *out,int w,int h){
    if(w<1||h<1||w>4096||h>4096||!out)return false;
    if(src->format==F_PNG)return png_scaled(src->p,src->n,out,w,h);
    if(src->format==F_JPG)return jpeg_scaled(src->p,src->n,out,w,h);
    const Bitmap *head=(const Bitmap*)src->p;
    int bytes=head->bpp/8,stride=align_up(src->w*bytes,4);
    for(int y=0;y<h;y++){
        int row=(2*y+1)*src->h/(2*h);
        if(head->h>0)row=src->h-1-row;
        const u8 *p=src->p+head->offset+row*stride;
        for(int x=0;x<w;x++){
            const u8 *s=p+((2*x+1)*src->w/(2*w))*bytes;
            out[y*w+x]=(s[2]<<16)|(s[1]<<8)|s[0];
        }
    }
    return true;
}
static Rect contain(Rect r,int w,int h){
    int width=r.w,height=r.h;
    if((i64)width*h<=(i64)height*w)height=max(1,(int)((i64)width*h/w));
    else width=max(1,(int)((i64)height*w/h));
    return box(cx(r)-width/2,cy(r)-height/2,width,height);
}
/* Own the resulting frame. The user can undo edits independently of
 * the thumbnail and zoom caches. Small sources are never enlarged. */
bool picture_canvas(int id,Color **out,int *width,int *height,bool *scaled){
    Source src;
    if(!source(id,&src))return false;
    int limit=min(CANVAS_AXIS,max(src.w,src.h));
    Rect r=contain(box(0,0,limit,limit),src.w,src.h);
    while(!canvas_fits(r.w,r.h)){
        limit=limit*7/8;
        r=contain(box(0,0,limit,limit),src.w,src.h);
    }
    Color *buf=page_acquire(r.w*r.h*4);
    if(!buf)return false;
    if(!scale(&src,buf,r.w,r.h)){page_release(buf);return false;}
    *out=buf;*width=r.w;*height=r.h;*scaled=r.w!=src.w||r.h!=src.h;
    return true;
}
static void discard(View *v){
    if(v->pixels)page_release(v->pixels);
    *v=(View){.id=-1};
}
static bool render(View *v,int id,bool thumb){
    if(v->id==id&&v->revision==file_revision[id])return v->pixels!=NULL;
    discard(v);
    v->id=id;v->revision=file_revision[id];
    Source src;
    if(!source(id,&src))return false;
    v->format=src.format;v->actual_w=src.w;v->actual_h=src.h;
    int axis=thumb?224:page_largest()<(40ull<<20)?1536:4096;
    int budget=thumb?224*224:page_largest()<(64ull<<20)?2<<20:8<<20;
    Rect target=contain(box(0,0,min(axis,src.w),min(axis,src.h)),src.w,src.h);
    v->w=target.w;v->h=target.h;
    while(v->w*v->h>budget){
        v->w=max(1,v->w*3/4);v->h=max(1,v->h*3/4);
    }
    v->pixels=page_acquire(v->w*v->h*4);
    if(!v->pixels)return false;
    if(!scale(&src,v->pixels,v->w,v->h)){
        page_release(v->pixels);v->pixels=NULL;return false;
    }
    if(!thumb)logf_("Gallery: %s %dx%d preview=%dx%d\n",formats[src.format],src.w,src.h,v->w,v->h);
    return true;
}
static bool wall_from(int id){
    if(!is_art(id))return false;
    Node *n=node(id);
    if(n->type==NODE_WALL){set_wallpaper(n->tag);return true;}
    /* The active viewer may already own a decoded copy. Avoid parsing
     * it twice, and avoid displacing the foreground user's view. */
    if(active.id==id&&active.revision==file_revision[id]&&active.pixels){
        custom_background(active.pixels,active.w,active.h);return true;
    }
    View tmp={.id=-1};
    if(!render(&tmp,id,false))return false;
    custom_background(tmp.pixels,tmp.w,tmp.h);
    discard(&tmp);return true;
}
void picture_wall(void){
    if(prefs.wall==4){
        if(wall_from(prefs.wall_file))return;
        set_wallpaper(0);return;
    }
    set_wallpaper(prefs.wall);
}
static void choose(int id){
    if(id!=album_id||id<0)discard(&active);
    album_id=id;zoom=100;pan_x=pan_y=0;last_click=0;dirty=true;
}
void photos_begin(int arg){
    choose(is_art(arg)?arg:-1);album_scroll=0;
}
void photos_close(void){
    discard(&active);
    for(int i=0;i<THUMBS;i++)discard(cache+i);
    album_id=-1;
}
static void preview(int id,Rect r){
    if(node(id)->type==NODE_WALL){
        wallpaper_preview(r,node(id)->tag,15);return;
    }
    View *slot=cache;
    for(int i=0;i<THUMBS;i++){
        View *p=cache+i;
        if(p->id==id&&p->revision==file_revision[id]){slot=p;break;}
        if(p->seen<slot->seen)slot=p;
    }
    if(slot->id!=id||slot->revision!=file_revision[id]){
        if(thumb_frame==frame_count){
            rounded(r,15,th.field,255);
            symbol(S_IMAGE,cx(r)-14,cy(r)-14,28,th.faint);
            dirty=true;return;
        }
        thumb_frame=frame_count;
        render(slot,id,true);
    }
    slot->seen=++last_used;
    if(slot->pixels)blit_image(r,slot->pixels,slot->w,slot->h,15);
    else center(cx(r),cy(r),M13,th.bad,"Görüntü açılamadı");
}
static void grid(Rect r){
    int x=r.x+22,y=r.y+13,w=r.w-44;
    text(x,y+20,B22,th.ink,"Resimler");
    btn(box(right(r)-161,y,139,38),DRAW,0,"Çizim aç",S_PEN,false,false);
    Rect area=box(x,y+60,w,r.h-91);
    int cols=max(2,w/248),cell=(w+16)/cols,height=(cell-16)*9/16+52;
    int visible=max(1,area.h/height);
    album_scroll=clamp(album_scroll,0,max(0,(album_count+cols-1)/cols-visible));
    Rect old=clip;clip=intersect(old,area);
    for(int j=0,i=cols*album_scroll;i<album_count;j++,i++){
        int px=x+j%cols*cell,py=area.y+j/cols*height;
        if(py>=bottom(area))break;
        Rect photo=box(px,py,cell-16,height-52);
        preview(album[i],photo);
        border(photo,15,is_hot(IMAGE,album[i])?th.accent:th.line,160);
        trunc_text(px+4,bottom(photo)+21,photo.w-8,B14,th.ink,node(album[i])->name);
        hit(box(px,py,photo.w,photo.h+36),IMAGE,album[i]);
    }
    clip=old;
}
static void render_photo(Rect r){
    bool stored=node(album_id)->type==NODE_PICTURE;
    if(stored&&!render(&active,album_id,false)){
        center(cx(r),cy(r)-13,B16,th.bad,"Görüntü açılamadı");
        center(cx(r),cy(r)+16,M14,th.subtle,"Dosyayı ve kullanılabilir belleği kontrol et.");
        return;
    }
    viewport=inset(r,7);
    base=contain(viewport,stored?active.w:16,stored?active.h:9);
    int w=max(1,base.w*zoom/100),h=max(1,base.h*zoom/100);
    int limit_x=max(0,(w-viewport.w)/2),limit_y=max(0,(h-viewport.h)/2);
    pan_x=clamp(pan_x,-limit_x,limit_x);pan_y=clamp(pan_y,-limit_y,limit_y);
    Rect frame=box(cx(base)-w/2+pan_x,cy(base)-h/2+pan_y,w,h);
    Rect old=clip;clip=intersect(old,viewport);
    if(stored)blit_image(frame,active.pixels,active.w,active.h,zoom==100?6:0);
    else wallpaper_preview(frame,node(album_id)->tag,zoom==100?6:0);
    hit(viewport,PAN,0);
    clip=old;
}
void photos_draw(Rect r){
    album_count=0;
    for(int i=1;i<FS_MAX;i++)if(is_art(i))album[album_count++]=i;
    if(album_id>=0&&!is_art(album_id))choose(-1);
    if(album_id<0){grid(r);return;}
    int x=r.x+22,y=r.y+13,w=r.w-44;
    bool file=node(album_id)->type==NODE_PICTURE;
    tool(box(x,y,36,36),LIBRARY,0,S_LEFT,"Tümü",false);
    int maxname=w-(file?452:263);
    trunc_text(x+46,y+18,maxname,B16,th.ink,node(album_id)->name);
    if(file){
        tool(box(x+w-399,y,36,36),PDF,0,S_PAPER,"PDF olarak kaydet · Ctrl + P",false);
        tool(box(x+w-357,y,36,36),SHARE,0,S_ARROWS,"Dışa aktar · Ctrl + E",false);
        btn(box(x+w-313,y,110,36),EDIT,0,"Düzenle",S_PEN,false,false);
    }
    btn(box(x+w-193,y,193,36),MAKE_WALL,0,"Duvar kâğıdı yap",S_IMAGE,true,false);
    Rect stage=box(x,y+54,w,r.h-130);
    rounded(stage,13,th.field,255);
    render_photo(stage);
    int by=bottom(r)-32;
    tool(box(cx(r)-95,by-18,36,36),PREVIOUS,0,S_LEFT,"Önceki",false);
    tool(box(cx(r)+59,by-18,36,36),NEXT,0,S_RIGHT,"Sonraki",false);
    int index=0;for(int i=0;i<album_count;i++)if(album[i]==album_id)index=i+1;
    char q[64];FMT(q,"%d / %d",index,album_count);center(cx(r),by,B14,th.subtle,q);
    if(file&&active.pixels)FMT(q,"%s    %d × %d",formats[active.format],active.actual_w,active.actual_h);
    else COPY(q,file?"Görüntü":"Duvar kâğıdı");
    trunc_text(x+3,by,w/2-105,M13,th.subtle,q);
    int edge=right(stage);
    tool(box(edge-141,by-17,34,34),ZOOM_OUT,0,S_MINIMIZE,"Uzaklaştır",false);
    tool(box(edge-34,by-17,34,34),ZOOM_IN,0,S_PLUS,"Yakınlaştır",false);
    FMT(q,"%%%d",zoom);
    Rect reset=box(edge-104,by-16,67,32);
    if(is_hot(RESET,0))rounded(reset,16,th.hover,250);
    center(cx(reset),by,B13,th.ink,q);
    tip(reset,RESET,0,"Pencereye sığdır · 0");
}
static void magnify(int target,int x,int y){
    if(album_id<0)return;
    int z=clamp(target,100,800);
    if(z==100)pan_x=pan_y=0;
    else{
        int dx=x-cx(viewport),dy=y-cy(viewport);
        pan_x=dx-((dx-pan_x)*z)/zoom;
        pan_y=dy-((dy-pan_y)*z)/zoom;
    }
    zoom=z;dirty=true;
    logf_("Gallery: zoom=%d\n",z);
}
void photos_event(Event e,Hit h){
    if(e.type==EV_KEY&&e.key==KEY_O&&(e.mods&MOD_CTRL)){
        picker_open(APP_PHOTOS,NODE_PICTURE,is_art(album_id)?node(album_id)->parent:FS_PICTURES);return;
    }
    int act=e.type==EV_RELEASE&&e.button==1?h.action:0;
    if(e.type==EV_SCROLL){
        if(album_id<0){album_scroll+=e.scroll>0?1:-1;dirty=true;}
        else magnify(e.scroll>0?zoom*4/5:zoom*5/4,e.x,e.y);
        return;
    }
    if(h.action==PAN&&album_id>=0){
        if(e.type==EV_PRESS&&e.button==1){
            if(last_click&&now-last_click<420){
                magnify(zoom>100?100:200,e.x,e.y);last_click=0;
            }else last_click=now;
            start_x=e.x-pan_x;start_y=e.y-pan_y;
        }else if(e.type==EV_MOVE&&zoom>100){
            pan_x=e.x-start_x;pan_y=e.y-start_y;last_click=0;dirty=true;
        }
        return;
    }
    if(e.type==EV_KEY){
        if(e.key==KEY_ESC||e.key==KEY_BACKSPACE)act=LIBRARY;
        if(e.key==KEY_LEFT)act=PREVIOUS;
        if(e.key==KEY_RIGHT||e.key==KEY_ENTER)act=NEXT;
        if(e.key==KEY_0||e.ch=='0')act=RESET;
        if(e.ch=='+'||e.ch=='=')act=ZOOM_IN;
        if(e.ch=='-')act=ZOOM_OUT;
        if(e.key==KEY_E&&(e.mods&MOD_CTRL))act=SHARE;
        if(e.key==KEY_P&&(e.mods&MOD_CTRL))act=PDF;
        if(e.key==KEY_C&&(e.mods&MOD_CTRL)&&is_art(album_id)&&node(album_id)->type==NODE_PICTURE){
            clipboard_picture(album_id);toast(S_COPY,"Görsel kopyalandı. Çizim’de Ctrl + V ile aç.");
        }
    }
    if(!act)return;
    dirty=true;
    switch(act){
        case IMAGE:choose(h.index);break;
        case LIBRARY:choose(-1);break;
        case PREVIOUS:case NEXT:{
            int idx=act==PREVIOUS?0:-1;
            for(int i=0;i<album_count;i++)if(album[i]==album_id){idx=i;break;}
            if(album_count)choose(album[(idx+(act==PREVIOUS?-1:1)+album_count)%album_count]);
            break;
        }
        case RESET:magnify(100,0,0);break;
        case ZOOM_IN:magnify(zoom*5/4,cx(viewport),cy(viewport));break;
        case ZOOM_OUT:magnify(zoom*4/5,cx(viewport),cy(viewport));break;
        case DRAW:launch(APP_PAINT,-1);break;
        case EDIT:if(is_art(album_id))launch(APP_PAINT,album_id);break;
        case PDF:
            if(is_art(album_id)&&node(album_id)->type==NODE_PICTURE&&render(&active,album_id,false))
                print_image(node(album_id)->name,active.pixels,active.w,active.h);
            break;
        case SHARE:if(is_art(album_id)&&node(album_id)->type==NODE_PICTURE)launch(APP_TRANSFER,album_id);break;
        case MAKE_WALL:
            if(!is_art(album_id))break;
            if(!wall_from(album_id)){toast(S_WARNING,"Fotoğraf duvar kâğıdı olarak açılamadı.");return;}
            prefs.wall=node(album_id)->type==NODE_WALL?node(album_id)->tag:4;
            prefs.wall_file=album_id;fs_change();
            logf_("Gallery: wallpaper=%d\n",album_id);
            toast(S_CHECK,"Duvar kâğıdı değiştirildi.");break;
    }
}
