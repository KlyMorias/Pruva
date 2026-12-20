#ifndef PRUVA_UI_H
#define PRUVA_UI_H
#include "gfx.h"
#include "input.h"
#include "platform.h"

#include "version.h"
#define WHITE 0xffffff
enum {OWNER_NONE=-10,OWNER_DESKTOP,OWNER_BAR,OWNER_DOCK,OWNER_POP,OWNER_MODAL,OWNER_SETUP,OWNER_WELCOME};
enum {ACTION_NONE=0,ACTION_BODY=-1,ACTION_TITLE=-2,ACTION_CLOSE=-3,ACTION_HIDE=-4,ACTION_MAX=-5,ACTION_GRIP=-6};
typedef struct {
    Color panel,sidebar,card,surface,field,hover,line,ink,subtle,faint,accent,on_accent,selected,bad,good;
    bool dark;
} Theme;
typedef struct {Rect r;int owner,action,index;const char *hint;} Hit;
extern Theme th;
extern int owner;
extern Hit hover,pressed;
extern bool dirty,repainting;
bool ui_partial(void);
bool ui_cursor_visible(void);
extern u64 now,frame_count;
extern Date today;
extern const char *months[12],*days[7];
extern const Color accents[6];
void theme_set(bool dark,int accent);
void ui_begin(void);
void ui_end(void);
void hit(Rect r,int action,int param);
void tip(Rect r,int action,int param,const char *hint);
Hit find_hit(int x,int y);
bool is_hot(int action,int param);
bool is_down(int action,int param);
void btn(Rect r,int action,int param,const char *title,int sym,bool primary,bool disabled);
void tool(Rect r,int action,int param,int sym,const char *hint,bool active);
void toggle(Rect r,int action,int param,bool value);
void chip(Rect r,int action,int param,const char *label,bool active);
void avatar(int x,int y,int radius,const char *name);
void card(Rect r,int radius);
void liquid_control(Rect r,int rad,bool hover);
void focus_ring(Rect r,int rad);
void panel(Rect r,int rad,bool active);
void label_icon(Rect r,int sym,int font,Color c,const char *label);
enum { ICON_COLOR,ICON_BLACK,ICON_WHITE,ICON_CLEAR };
void icon_style(int id,int x,int y,int size,int style);
void app_icon(int id,int x,int y,int size);
void welcome_draw(void);
void welcome_input(Event e,Hit h);
void splash(int progress);
void ui_init(void);
void ui_event(Event e);
void ui_tick(void);
void ui_frame(void);
#endif
