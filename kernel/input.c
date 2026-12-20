#include "input.h"
#include "gfx.h"
int pointer_x,pointer_y,pointer_buttons,pointer_speed=10;
bool layout_us;
u8 keys_down[256];
enum { EVENT_CAPACITY=1024, EVENT_MASK=EVENT_CAPACITY-1 };
static Event events[EVENT_CAPACITY];
static unsigned head,tail;
static int rx,ry;
static bool caps;
bool input_caps(void){return caps;}
static void push(Event e){
    if(e.type==EV_MOVE && head!=tail && events[(head-1)&EVENT_MASK].type==EV_MOVE){
        events[(head-1)&EVENT_MASK]=e;return;
    }
    events[head]=e;
    head=(head+1)&EVENT_MASK;
    if(head==tail)tail=(tail+1)&EVENT_MASK;
}
bool event_read(Event *e){
    if(head==tail)return false;
    *e=events[tail];memset(events+tail,0,sizeof *e);tail=(tail+1)&EVENT_MASK;return true;
}
static int mods(void){
    return (keys_down[KEY_LSHIFT]||keys_down[KEY_RSHIFT]?MOD_SHIFT:0)|
           (keys_down[KEY_LCTRL]||keys_down[KEY_RCTRL]?MOD_CTRL:0)|
           (keys_down[KEY_LMETA]||keys_down[KEY_RMETA]?MOD_META:0)|
           (keys_down[KEY_LALT]?MOD_ALT:0)|(keys_down[KEY_ALTGR]?MOD_ALTGR:0);
}
void key_change(u8 code,bool down){
    if(code<4)return;
    if(!keys_down[code]&&!down)return;
    if(down&&code==KEY_CAPS&&!keys_down[code])caps=!caps;
    keys_down[code]=down;
    int mod=mods();
    Event e={.type=down?EV_KEY:EV_KEYUP,.key=code==KEY_KP_ENTER?KEY_ENTER:code,.mods=mod};
    e.ch=key_char(code,mod,caps,layout_us);
    push(e);
}
void pointer_move(int dx,int dy,int buttons,int wheel,bool absolute){
    int ox=pointer_x,oy=pointer_y;
    if(absolute){
        pointer_x=clamp(dx,0,boot->width-1)*sw/boot->width;
        pointer_y=clamp(dy,0,boot->height-1)*sh/boot->height;
    }
    else{
        rx+=dx*pointer_speed;ry+=dy*pointer_speed;
        pointer_x+=rx/10;pointer_y+=ry/10;rx%=10;ry%=10;
    }
    pointer_x=clamp(pointer_x,0,sw-1);pointer_y=clamp(pointer_y,0,sh-1);
    Event e={.type=EV_MOVE,.x=pointer_x,.y=pointer_y,.mods=mods(),.button=pointer_buttons};
    if(ox!=pointer_x||oy!=pointer_y)push(e);
    for(int i=1;i<=4;i*=2)if((buttons^pointer_buttons)&i){
        e.button=i;e.type=buttons&i?EV_PRESS:EV_RELEASE;push(e);
    }
    pointer_buttons=buttons;
    if(wheel){e.type=EV_SCROLL;e.scroll=wheel;push(e);}
}
void input_init(void){
    pointer_x=sw/2;pointer_y=sh/2;
    ps2_init();usb_init();
}
void input_poll(void){ps2_poll();usb_poll();}
