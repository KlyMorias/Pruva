#pragma once
#include "usb_device.h"
#include "platform.h"
#include "pci.h"
#include "io.h"

/* UHCI, OHCI and EHCI share software enumeration. Unlike xHCI, the host
 * controller does not own a device address table or parse USB requests. */
enum { CLASSIC_MAX=8, CLASSIC_INPUTS=12, CLASSIC_PORTS=15,
       USB_FULL=1, USB_LOW=2, USB_HIGH=3, USB_PENDING=-1,USB_STOPPED=-2,
       INPUT_PENDING=32, INPUT_FRAMES=32 };
typedef struct ClassicHost ClassicHost;
typedef struct ClassicDevice ClassicDevice;
typedef struct {
    u8 address,ep,speed,toggle,hub,port,interval;
    u16 packet;
} UsbPipe;
typedef struct PACK {u8 type,request;u16 value,index,length;} UsbRequest;
typedef struct {u8 id;u64 due;} UsbPort;
typedef struct {
    ClassicDevice *device;
    UsbPipe pipe;
    UsbInput input;
    u8 *report;
    int kind;
    unsigned next,count,stride;
} Listener;
static inline u8 *report_buffer(const Listener *l,unsigned index){
    return l->report+index*l->stride;
}
/* Periodic frame lists use shared suffixes. Each bit of a higher service
 * interval doubles the stride, so two chains cannot fork after joining. */
typedef struct {u32 frame[INPUT_FRAMES],next[CLASSIC_INPUTS];} UsbSchedule;
void classic_schedule(UsbSchedule *s,const ClassicHost *c,const u32 *links,u32 end);
typedef struct {
    const char *name;
    bool (*start)(ClassicHost *c,Pci *pci);
    bool (*online)(ClassicHost *c,int port,bool *change);
    int (*reset)(ClassicHost *c,int port);
    /* Only requests use endpoint zero. The setup and data buffers are
     * DMA-safe. A bulk transfer always fits in the current 4 KiB page. */
    int (*transfer)(ClassicHost *c,UsbPipe *pipe,UsbRequest *setup,bool read,void *data,int length);
    void (*attach)(ClassicHost *c);
    void (*arm)(ClassicHost *c,int index);
    int (*poll)(ClassicHost *c,int index);
    void (*stop)(ClassicHost *c,int index);
} HostOps;
struct ClassicHost {
    const HostOps *ops;
    void *state;
    UsbRequest *request;
    u8 *data;
    int ports;
    UsbPort root[CLASSIC_PORTS];
    Listener input[CLASSIC_INPUTS];
    u64 next_probe;
    bool failed;
};
static inline u32 dma32(const volatile void *address){return (u32)(u64)address;}
static inline bool classic_wait(volatile u32 *r,u32 mask,u32 value,int ms){
    u64 until=millis()+ms;
    do{if((*r&mask)==value)return true;relax();}while(millis()<until);
    return false;
}
extern const HostOps uhci_ops,ohci_ops,ehci_ops;
void classic_init(void);
void classic_poll(void);
