#ifndef PRUVA_GFX_H
#define PRUVA_GFX_H
#include "base.h"
#include "assets.h"
/* The same outline is used on title bars, the desktop, the dock and
 * application surfaces. Tint and size adapt to the surface. */
enum {
    I_ARCHIVE=S_ARCHIVE,I_TABLE=S_TABLE,I_CALC=S_CALCULATOR,I_CALENDAR=S_CALENDAR,I_CLOCK=S_CLOCK,I_DISK=S_DISK,
    I_DOC=S_FILE,I_FILES=S_FOLDER,I_FOLDER=S_FOLDER,I_GAMES=S_ROUTE,
    I_GUIDE=S_BOOK,I_HOME=I_PRUVA,I_LAUNCH=S_GRID,I_MONITOR=S_PULSE,
    I_MUSIC=S_MUSIC,I_NOTES=S_NOTE,I_ORBIT=S_PLANET,I_PAINT=S_PALETTE,
    I_PHOTOS=S_IMAGE,I_PLAYER=S_HEADPHONES,I_SAND=S_SAND,I_SETTINGS=S_SETTINGS,
    I_SETUP=S_DOWNLOAD,I_STUDIO=S_CODE,I_TERMINAL=S_TERMINAL,I_TRANSFER=S_ARROWS,
    I_TRASH=S_TRASH,I_WEB=S_GLOBE,I_VIDEO=S_MOVIE,I_PAPER=S_PAPER,I_WRITER=S_WRITER,I_RECORDER=S_RECORDER
};


typedef struct {int x,y,w,h;} Rect;
typedef u32 Color;
static inline Rect box(int x,int y,int w,int h){return (Rect){x,y,w,h};}
static inline int right(Rect r){return r.x+r.w;}
static inline int bottom(Rect r){return r.y+r.h;}
static inline int cx(Rect r){return r.x+r.w/2;}
static inline int cy(Rect r){return r.y+r.h/2;}
static inline Rect inset(Rect r,int d){return box(r.x+d,r.y+d,r.w-2*d,r.h-2*d);}
static inline Rect offset(Rect r,int dx,int dy){return box(r.x+dx,r.y+dy,r.w,r.h);}
static inline bool inside(Rect r,int x,int y){return x>=r.x&&y>=r.y&&x<right(r)&&y<bottom(r);}
static inline Rect intersect(Rect a,Rect b){
    int x=max(a.x,b.x),y=max(a.y,b.y);
    return box(x,y,max(0,min(right(a),right(b))-x),max(0,min(bottom(a),bottom(b))-y));
}
static inline Color mix(Color dst,Color src,u32 a){
    u32 b=256-a;
    return ((((dst&0xff00ff)*b+(src&0xff00ff)*a)&0xff00ff00)|
            (((dst&0x00ff00)*b+(src&0x00ff00)*a)&0x00ff0000))>>8;
}
static inline float rootf(float n){float x;__asm__("sqrtss %1,%0":"=x"(x):"x"(n));return x;}
extern int sw,sh;
extern Rect clip;
extern Color *pixels,*wall;
extern int screen_light,screen_scale,cursor_size;
int minimum_scale(void);
int maximum_scale(void);
bool gfx_resize(int scale);
void display_map(void);
#define SCREEN (box(0,0,sw,sh))
void gfx_init(const u8 *pack,int bytes);
void set_wallpaper(int id);
void background(void);
const u8 *font_binary(int id,size_t *bytes);
const u8 *user_manual(size_t *bytes);
const u8 *demo_clip(size_t *bytes);
const u8 *demo_wave(size_t *bytes);
const void *application_package(int id,size_t *n);
void wallpaper_preview(Rect r,int index,int radius);
void custom_background(const Color *src,int w,int h);
void picture(Rect r,int radius,int id);
void fill(Rect r,Color c,int alpha);
void rounded(Rect r,int radius,Color c,int alpha);
void border(Rect r,int radius,Color c,int alpha);
void gradient(Rect r,int radius,Color top,Color bottom);
void shadow(Rect r,int radius,int depth,int opacity);
enum { GLASS_CLEAR,GLASS_FROST,GLASS_SOLID };
extern int glass_finish;
void glass_surface(Rect r,int radius,Color c,int alpha,int finish);
void frosted(Rect r,int radius,Color c,int alpha);
void circle(int x,int y,int radius,Color c,int alpha);
void segment(int x1,int y1,int x2,int y2,int width,Color c);
void icon(int id,int x,int y,int size);
void symbol(int id,int x,int y,int size,Color c);
void artwork(int id,int x,int y,int size,int tone);
void glyph_icon(int id,int x,int y,int size,Color c,int opacity,bool tint);
void blit_image(Rect dest,const Color *src,int w,int h,int radius);
int tw(int font,const char *s);
int glyph_step(int font,u32 code);
void text_run(int x,int y,int font,Color color,const char *s,int bytes,bool italic);
int twn(int font,const char *s,int bytes);
int font_size(int font);
void text_to(Color *target,int pitch,Rect bounds,int x,int y,int font,Color color,const char *s);
void text(int x,int y,int font,Color c,const char *s);
void center(int x,int y,int font,Color c,const char *s);
void endtext(int x,int y,int font,Color c,const char *s);
void trunc_text(int x,int y,int maxw,int font,Color c,const char *s);
int paragraph(int x,int y,int width,int font,Color c,int spacing,const char *s);
void present(Rect r);
void present_cursor(bool full,bool cursor);
#endif
