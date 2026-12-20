#ifndef PRUVA_INPUT_H
#define PRUVA_INPUT_H
#include "base.h"
/* Physical keys are USB HID usages, including on the i8042 path. */
enum {
    KEY_A=4,KEY_B,KEY_C,KEY_D,KEY_E,KEY_F,KEY_G,KEY_H,KEY_I,KEY_J,KEY_K,KEY_L,KEY_M,KEY_N,KEY_O,KEY_P,KEY_Q,KEY_R,KEY_S,KEY_T,KEY_U,KEY_V,KEY_W,KEY_X,KEY_Y,KEY_Z,
    KEY_1,KEY_2,KEY_3,KEY_4,KEY_5,KEY_6,KEY_7,KEY_8,KEY_9,KEY_0,
    KEY_ENTER=40,KEY_ESC,KEY_BACKSPACE,KEY_TAB,KEY_SPACE,KEY_MINUS,KEY_EQUAL,KEY_LBRACKET,KEY_RBRACKET,KEY_BACKSLASH,KEY_HASH,KEY_SEMI,KEY_QUOTE,KEY_GRAVE,KEY_COMMA,KEY_DOT,KEY_SLASH,KEY_CAPS,
    KEY_F1,KEY_F2,KEY_F3,KEY_F4,KEY_F5,KEY_F6,KEY_F7,KEY_F8,KEY_F9,KEY_F10,KEY_F11,KEY_F12,
    KEY_PRINT,KEY_SCROLL,KEY_PAUSE,KEY_INSERT,KEY_HOME,KEY_PGUP,KEY_DELETE,KEY_END,KEY_PGDN,KEY_RIGHT,KEY_LEFT,KEY_DOWN,KEY_UP,
    KEY_NUM=83,KEY_KP_ENTER=88,KEY_MENU=101,
    KEY_MUTE=127,KEY_LOUDER,KEY_QUIETER,KEY_PLAY_PAUSE=164,KEY_SONG_PREVIOUS,KEY_SONG_NEXT,
    KEY_BRIGHTER,KEY_DIMMER,KEY_BROWSER_BACK,KEY_BROWSER_FORWARD,
    KEY_LCTRL=224,KEY_LSHIFT,KEY_LALT,KEY_LMETA,KEY_RCTRL,KEY_RSHIFT,KEY_ALTGR,KEY_RMETA
};
enum { MOD_SHIFT=1,MOD_CTRL=2,MOD_ALT=4,MOD_META=8,MOD_ALTGR=16 };
enum { EV_MOVE=1,EV_PRESS,EV_RELEASE,EV_SCROLL,EV_KEY,EV_KEYUP };
typedef struct {
    int type,x,y,button,scroll,key,mods;
    u32 ch;
} Event;
extern int pointer_x,pointer_y,pointer_buttons,pointer_speed;
extern bool layout_us, ps2_mouse,ps2_keyboard;
extern bool usb_mouse,usb_keyboard;
extern u8 keys_down[256];
bool input_caps(void);
void input_init(void);
void input_poll(void);
bool event_read(Event *e);
void pointer_move(int dx,int dy,int buttons,int scroll,bool absolute);
void key_change(u8 code,bool down);
void ps2_init(void);
void ps2_poll(void);
void usb_init(void);
void usb_poll(void);
u32 key_char(int usage,int mods,bool caps,bool us);
int utf8_write(char *out,u32 c);
u32 utf8_next(const char **s);
u32 lower_ch(u32 c);
bool name_suffix(const char *name,const char *lower_ext);
bool search_match(const char *s,const char *term);
int prev_char(const char *s,int pos);
int next_char(const char *s,int pos);
#endif
