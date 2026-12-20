#pragma once
#include "usb_storage.h"
#include "hid.h"
typedef struct {u8 number,kind,addr,interval;u16 maxpkt,descriptor;} Interface;
enum { PEN_PARTNER=6 };
/* Original Wacom PenPartner exposes its absolute report as vendor data.
 * Only its documented feature report selects pen mode. */
static inline bool pen_partner(u16 vendor,u16 product,const Interface *it){
    return vendor==0x056a&&!product&&it->kind==2&&!it->number&&it->maxpkt>=7;
}
typedef struct {
    HidState old;
    HidLayout *layout;
    u64 next_repeat,contact_time;
    int move_x,move_y,travel,scroll,flags;
    u8 repeat,kind;
} UsbInput;
void usb_input_open(UsbInput *h,int kind,HidLayout *layout);
void usb_input_report(UsbInput *h,const u8 *p,int n);
void usb_input_close(UsbInput *h);
void usb_input_repeat(UsbInput *h,u64 now);
int usb_interfaces(const u8 *data,int total,int speed,Interface out[4],bool tablet);
bool usb_bot_pipes(const u8 *b,int length,int *in,int *out,int *rsize,int *tsize);
typedef int (*BulkTransfer)(void *,bool,void *,int);
typedef struct {
    bool ready;
    u8 *bounce,*headers;
    u32 tag;
    void *context;
    BulkTransfer io;
} UsbBot;
void usb_bot_start(UsbBot *b,void *context,BulkTransfer io);
void usb_bot_stop(UsbBot *b);
