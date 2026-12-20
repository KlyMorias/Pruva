#pragma once
#include "storage.h"
/* Read-only USB media never join the installation target array. */
enum { USB_DISKS=8 };
extern Drive removable[USB_DISKS];
extern int removable_count;
extern u32 usb_media_epoch;
void removable_probe(void);
