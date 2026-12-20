/* Periodic schedule shared by UHCI, OHCI and EHCI. A frame is 1 ms.
 * Shorter high-speed intervals are selected by the EHCI microframe mask.
 * The frame list repeats every 32 ms (length of the OHCI HCCA table).
 * Use the nearest supported power of two at or below bInterval. */
#include "usb_classic.h"
void classic_schedule(UsbSchedule *s,const ClassicHost *c,const u32 *links,u32 end){
    for(unsigned j=0;j<INPUT_FRAMES;j++)s->frame[j]=end;
    for(int i=0;i<CLASSIC_INPUTS;i++)s->next[i]=end;
    for(unsigned stride=1;stride<=INPUT_FRAMES;stride*=2){
        for(unsigned i=0;i<CLASSIC_INPUTS;i++){
            const Listener *l=c->input+i;
            if(!l->device)continue;
            const UsbPipe *p=&l->pipe;
            unsigned interval=p->speed==USB_HIGH?1u<<(clamp(p->interval,4,16)-4):(unsigned)max(p->interval,1);
            if(interval<stride||(stride<INPUT_FRAMES&&interval>=2*stride))continue;
            unsigned phase=i%stride;
            s->next[i]=s->frame[phase];
            for(unsigned j=phase;j<INPUT_FRAMES;j+=stride)s->frame[j]=links[i];
        }
    }
}
