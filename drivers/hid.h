#pragma once
#include "input.h"
/* Decode only input reports. Output, vendor and feature reports are
 * never sent in response to descriptors. Positions are normalized to
 * the inclusive range 0..32767; relative movement remains in counts. */
enum { HID_KEYS=1,HID_POINTER=2,HID_MEDIA=4,HID_SCREEN=8,HID_PAD=16 };
typedef struct HidLayout HidLayout;
typedef struct {
    u8 key[32],buttons;
    int x,y,wheel,contacts;
    bool absolute,touch,pad,move;
} HidState;
static inline bool hid_down(const HidState *s,u8 key){return (s->key[key>>3]>>(key&7))&1;}
static inline void hid_press(HidState *s,u8 key){s->key[key>>3]|=1u<<(key&7);}
HidLayout *hid_parse(const u8 *descriptor,int length,int packet);
int hid_capabilities(const HidLayout *layout);
bool hid_decode(HidLayout *layout,const u8 *data,int length,HidState *state);
