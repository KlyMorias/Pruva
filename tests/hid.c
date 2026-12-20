/* Synthetic, byte-exact USB HID reports. This test does not access a host
 * keyboard, microphone or USB device. Exercise the same parser as all four
 * host controllers, including short packets and device removal. */
#include "usb_classic.h"
#include <assert.h>
#include <stdio.h>
static BootInfo display={.width=1440,.height=900};
BootInfo *boot=&display;
static u64 now;
static int keys[256],moves,last_x,last_y,pressed,wheel,clicks;
static bool absolute;
u64 millis(void){return now;}
void key_change(u8 k,bool down){keys[k]=down?keys[k]+1:0;}
void pointer_move(int x,int y,int buttons,int delta,bool abs){
    last_x=x;last_y=y;wheel=delta;absolute=abs;moves++;
    if((buttons&1)&&!(pressed&1))clicks++;
    pressed=buttons;
}
static const u8 board[]={
    5,1,9,6,0xa1,1,0x85,1,5,7,0x19,0xe0,0x29,0xe7,0x15,0,0x25,1,
    0x75,1,0x95,8,0x81,2,0x75,8,0x95,1,0x81,3,
    0x19,0,0x29,0x65,0x25,0x65,0x75,8,0x95,6,0x81,0,0xc0,
    5,12,9,1,0xa1,1,0x85,2,0x15,0,0x26,255,3,0x19,0,0x2a,255,3,
    0x75,16,0x95,1,0x81,0,0xc0
};
static const u8 bitmap[]={
    5,1,9,6,0xa1,1,5,7,0x19,4,0x29,0x7f,0x15,0,0x25,1,
    0x75,1,0x95,124,0x81,2,0xc0
};
static const u8 mouse[]={
    5,1,9,2,0xa1,1,9,1,0xa1,0,5,9,0x19,1,0x29,5,0x15,0,0x25,1,
    0x75,1,0x95,5,0x81,2,0x75,3,0x95,1,0x81,1,5,1,9,0x30,9,0x31,
    0x16,0,0xf8,0x26,255,7,0x75,12,0x95,2,0x81,6,9,0x38,0x15,0x81,
    0x25,127,0x75,8,0x95,1,0x81,6,0xc0,0xc0
};
static const u8 pad[]={
    5,13,9,5,0xa1,1,0x85,4,9,0x42,0x15,0,0x25,1,0x75,1,0x95,1,
    0x81,2,0x75,7,0x81,3,0xa4,5,1,9,0x30,9,0x31,0x26,255,15,
    0x75,16,0x95,2,0x81,2,0xb4,9,0x54,0x25,10,0x75,8,0x81,2,0xc0
};
static void keyboard_test(void){
    HidLayout *m=hid_parse(board,sizeof board,9);
    assert(hid_capabilities(m)==(HID_KEYS|HID_MEDIA));
    assert(!hid_parse(board,sizeof board,8));
    UsbInput a,b;
    usb_input_open(&a,1,m);usb_input_open(&b,1,NULL);
    assert(usb_keyboard&&!usb_mouse);
    u8 chord[]={1,2,0,4,8,0,0,0,0};
    usb_input_report(&a,chord,9);
    assert(keys[KEY_LSHIFT]==1&&keys[KEY_A]&&keys[KEY_E]);
    usb_input_report(&b,chord+1,8);
    assert(keys[KEY_LSHIFT]==1&&keys[KEY_A]==1);
    u8 media[]={2,0xe9,0};
    usb_input_report(&a,media,3);
    assert(keys[KEY_LOUDER]&&keys[KEY_A]&&keys[KEY_LSHIFT]);
    now=495;usb_input_repeat(&a,now);
    assert(keys[KEY_LOUDER]==2);
    media[1]=0xcd;usb_input_report(&a,media,3);
    assert(keys[KEY_PLAY_PAUSE]&&!keys[KEY_LOUDER]);
    media[1]=0x24;media[2]=2;
    usb_input_report(&a,media,3);
    assert(keys[KEY_BROWSER_BACK]&&!keys[KEY_PLAY_PAUSE]);
    media[1]=0x6f;media[2]=0;usb_input_report(&a,media,3);
    assert(keys[KEY_BRIGHTER]&&!keys[KEY_BROWSER_BACK]);
    usb_input_close(&b);
    assert(usb_keyboard&&keys[KEY_A]&&keys[KEY_LSHIFT]);
    chord[1]=0;chord[3]=1;
    usb_input_report(&a,chord,9);
    assert(keys[KEY_A]&&keys[KEY_LSHIFT]); /* rollover */
    chord[3]=0;
    usb_input_report(&a,chord,8); /* incomplete */
    assert(keys[KEY_A]&&keys[KEY_LSHIFT]);
    usb_input_report(&a,chord,9);
    assert(!keys[KEY_LSHIFT]&&!keys[KEY_A]&&keys[KEY_E]&&keys[KEY_BRIGHTER]);
    usb_input_close(&a);
    assert(!usb_keyboard&&!keys[KEY_E]&&!keys[KEY_BRIGHTER]);
    usb_input_open(&b,5,hid_parse(bitmap,sizeof bitmap,16));
    u8 bits[16]={255,255,255,255};
    usb_input_report(&b,bits,16);
    for(int i=4;i<36;i++)assert(keys[i]);
    usb_input_close(&b);
    for(int i=0;i<256;i++)assert(!keys[i]);
}
static void mouse_test(void){
    UsbInput a,b;
    usb_input_open(&a,5,hid_parse(mouse,sizeof mouse,5));
    assert(usb_mouse&&a.flags==HID_POINTER);
    u8 event[]={9,0xfd,0x1f,0x40,255};
    usb_input_report(&a,event,5);
    assert(pressed==1&&last_x==-3&&last_y==1025&&!absolute&&wheel==1);
    assert(keys[KEY_BROWSER_BACK]);
    usb_input_open(&b,2,NULL);
    usb_input_report(&b,event,3);
    usb_input_close(&a);
    assert(!keys[KEY_BROWSER_BACK]&&pressed==1&&usb_mouse);
    usb_input_close(&b);assert(!pressed&&!usb_mouse);
}
static void touch_test(void){
    UsbInput a;
    u8 screen[sizeof pad];memcpy(screen,pad,sizeof pad);screen[3]=4;
    usb_input_open(&a,5,hid_parse(screen,sizeof screen,7));
    assert(usb_mouse&&a.flags==HID_SCREEN);
    u8 tap[]={4,1,255,15,0,8,1};
    usb_input_report(&a,tap,sizeof tap);
    assert(absolute&&last_x==1439&&last_y==450&&pressed==1);
    usb_input_close(&a);assert(!pressed);
    usb_input_open(&a,5,hid_parse(pad,sizeof pad,7));assert(a.flags==HID_PAD);
    int old=clicks;
    usb_input_report(&a,tap,sizeof tap);
    now+=100;tap[1]=0;tap[6]=0;
    usb_input_report(&a,tap,sizeof tap);
    assert(clicks==old+1&&!pressed);
    tap[1]=1;tap[6]=1;
    usb_input_report(&a,tap,sizeof tap);
    tap[2]-=100;tap[4]=110;
    usb_input_report(&a,tap,sizeof tap);
    assert(last_x<0&&last_y>0&&!absolute);
    tap[6]=2;usb_input_report(&a,tap,sizeof tap);
    tap[5]=9;usb_input_report(&a,tap,sizeof tap);
    assert(wheel==2&&!absolute);
    tap[1]=tap[6]=0;usb_input_report(&a,tap,sizeof tap);
    assert(clicks==old+1);
    usb_input_close(&a);assert(!usb_mouse);
}
static u32 seed=58433;
static u32 random_byte(void){seed=seed*1664525u+1013904223u;return seed>>24;}
static void malformed(void){
    Interface out[4];
    u8 cfg[]={9,2,34,0,1,1,0,128,10,9,4,3,0,1,3,0,0,0,
        9,0x21,17,1,0,1,0x22,sizeof pad,0,7,5,129,3,64,0,5};
    assert(usb_interfaces(cfg,sizeof cfg,2,out,false)==1&&out[0].kind==5&&
            out[0].descriptor==sizeof pad&&out[0].number==3);
    cfg[26]=20;
    assert(!usb_interfaces(cfg,sizeof cfg,2,out,false));
    assert(!hid_parse(NULL,6,32)&&!hid_parse(pad,4097,64));
    assert(!hid_parse(pad,sizeof pad-1,7));
    for(int i=0;i<24000;i++){
        const u8 *d=i%3==0?pad:i%3==1?board:mouse;
        int n=i%3==0?sizeof pad:i%3==1?sizeof board:sizeof mouse;
        u8 bytes[256],packet[256];
        memcpy(bytes,d,n);
        if(i&2)n=1+random_byte()%n;
        for(int j=0;j<1+i%6;j++)bytes[random_byte()%n]=random_byte();
        HidLayout *m=hid_parse(bytes,n,256);
        if(!m)continue;
        for(int k=0;k<4;k++){
            int length=random_byte();
            for(int j=0;j<length;j++)packet[j]=random_byte();
            packet[0]=(int[]){0,1,2,4}[k];
            HidState s;
            if(hid_decode(m,packet,length,&s)&&s.absolute)
                assert(s.x>=0&&s.y>=0&&s.x<32768&&s.y<32768);
        }
        page_release(m);
    }
}
/* Build lists with mixed intervals and empty slots. Walk exactly what the
 * controller sees, checking latency, duplicate links and termination. */
static void schedule_test(void){
    ClassicHost host={0};
    UsbSchedule s;
    u32 links[CLASSIC_INPUTS];
    for(int i=0;i<CLASSIC_INPUTS;i++)links[i]=i+1;
    for(int trial=0;trial<5000;trial++){
        unsigned period[CLASSIC_INPUTS]={0};
        for(unsigned i=0;i<CLASSIC_INPUTS;i++){
            Listener *l=host.input+i;
            if(!trial||(random_byte()&3)==0){l->device=NULL;continue;}
            l->device=(ClassicDevice*)&host;
            bool high=random_byte()&1;
            l->pipe.speed=high?USB_HIGH:USB_FULL;
            unsigned v=1+random_byte()%(high?16:255);
            l->pipe.interval=v;
            unsigned ms=high?(1u<<(v-1))/8:v;
            unsigned k=1;
            while(k<INPUT_FRAMES&&k*2<=ms)k*=2;
            period[i]=k;
        }
        classic_schedule(&s,&host,links,0);
        for(unsigned frame=0;frame<INPUT_FRAMES;frame++){
            u32 mask=0;
            for(u32 id=s.frame[frame];id;id=s.next[id-1]){
                assert(id<=CLASSIC_INPUTS);
                unsigned bit=1u<<(id-1);
                assert(!(mask&bit));
                mask|=bit;
            }
            for(unsigned i=0;i<CLASSIC_INPUTS;i++){
                unsigned k=period[i];
                assert(!!(mask&(1u<<i))==(k&&frame%k==i%k));
            }
        }
    }
    printf("PASS USB periodic lists, 5000 schedules, mixed speeds, intervals, detach\n");
}
int main(void){
    schedule_test();
    keyboard_test();mouse_test();touch_test();malformed();
    printf("PASS USB HID arrays, rollover, media IDs, bitmap, 12-bit pointer, tablet, tap, scroll, unplug, 24000 mutations (%d moves)\n",moves);
}
