#pragma once
#include "removable.h"
void *usb_bulk_port(int index);
bool usb_bulk_read(void *port,const u8 *command,int length,void *dst,u32 size);
void *classic_bulk_port(int index);
