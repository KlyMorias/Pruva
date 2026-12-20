#include "input.h"
#include "io.h"
bool ps2_mouse, ps2_keyboard;
static int plen=3;
static bool have_controller;
static const u8 scancode[128]={
    0,41,30,31,32,33,34,35,36,37,38,39,45,46,42,43,
    20,26,8,21,23,28,24,12,18,19,47,48,40,224,4,22,
    7,9,10,11,13,14,15,51,52,53,225,49,29,27,6,25,
    5,17,16,54,55,56,229,85,226,44,57,58,59,60,61,62,
    63,64,65,66,67,83,71,95,96,97,86,92,93,94,87,89,
    90,91,98,99,0,0,100,68,69
};
static const u8 extended[128]={
    [0x20]=KEY_MUTE,[0x2e]=KEY_QUIETER,[0x30]=KEY_LOUDER,[0x22]=KEY_PLAY_PAUSE,
    [0x6a]=KEY_BROWSER_BACK,[0x69]=KEY_BROWSER_FORWARD,
    [0x10]=KEY_SONG_PREVIOUS,[0x19]=KEY_SONG_NEXT,
    [28]=88,[29]=228,[53]=84,[55]=70,[56]=230,
    [71]=74,[72]=82,[73]=75,[75]=80,[77]=79,[79]=77,[80]=81,[81]=78,
    [82]=73,[83]=76,[91]=227,[92]=231,[93]=101
};
static bool wait_write(void){
    u64 end=millis()+45;do{if(!(in8(0x64)&2))return true;relax();}while(millis()<end);return false;
}
static bool command(u8 v){if(!wait_write())return false;out8(0x64,v);return true;}
static bool byte(u8 v){if(!wait_write())return false;out8(0x60,v);return true;}
static int get(int timeout){
    u64 end=millis()+timeout;
    do{if(in8(0x64)&1)return in8(0x60);relax();}while(millis()<end);
    return -1;
}
static void flush(void){for(int i=0;i<64 && (in8(0x64)&1);i++)in8(0x60);}
static bool mouse_cmd(u8 c){return command(0xd4)&&byte(c)&&get(65)==0xfa;}
void ps2_init(void){
    if(in8(0x64)==0xff)return;
    command(0xad);command(0xa7);flush();
    if(!command(0x20))return;
    int cfg=get(50);
    if(cfg<0)return;
    have_controller=true;
    command(0x60);byte((cfg|0x40)&~0x33);
    command(0xae);command(0xa8);
    if(byte(0xf4))ps2_keyboard=get(100)==0xfa;
    if(mouse_cmd(0xf6)){
        if(mouse_cmd(0xf3)&&mouse_cmd(200)&&mouse_cmd(0xf3)&&mouse_cmd(100)&&mouse_cmd(0xf3)&&mouse_cmd(80)&&mouse_cmd(0xf2)){
            int id=get(50);if(id==3||id==4)plen=4;
        }
        ps2_mouse=mouse_cmd(0xf4);
    }
    logf_("PS/2 keyboard=%d mouse=%d packet=%d\n",ps2_keyboard,ps2_mouse,plen);
}
void ps2_poll(void){
    if(!have_controller)return;
    static u8 mb[4];static int mi,skip;static bool ext;
    for(int i=0;i<128;i++){
        u8 s=in8(0x64);
        if(!(s&1)||s==0xff)break;
        u8 b=in8(0x60);
        if(s&0xc0){mi=0;ext=false;continue;}
        if(s&32) {
            if(!mi&&!(b&8))continue;
            mb[mi++]=b;
            if(mi<plen)continue;
            mi=0;if(mb[0]&0xc0)continue;
            int dx=mb[1]-((mb[0]&16)?256:0);
            int dy=mb[2]-((mb[0]&32)?256:0);
            int wheel=plen==4?((int)(i8)(mb[3]<<4)>>4):0;
            pointer_move(dx,-dy,mb[0]&7,wheel,false);
        }else{
            if(skip){skip--;continue;}
            if(b==0xe1){skip=5;continue;}
            if(b==0xe0){ext=true;continue;}
            u8 k=(ext?extended:scancode)[b&0x7f];ext=false;
            if(k)key_change(k,!(b&128));
        }
    }
}
