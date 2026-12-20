/* High Definition Audio, 48 kHz stereo PCM. Probe the codec's connection
 * graph instead of assuming that pins have the same IDs on every chip. */
#include "hda.h"
#include "platform.h"
#include "io.h"

enum {
    GCAP=0,GCTL=8,STATESTS=0x0e,INTCTL=0x20,
    CORBL=0x40,CWP=0x48,CRP=0x4a,CCTL=0x4c,CSIZE=0x4e,
    RIRBL=0x50,RWP=0x58,RINTCNT=0x5a,RCTL=0x5c,RSTS=0x5d,RSIZE=0x5e,
    SD=0x80,CTL=0,STS=3,LPIB=4,CBL=8,LVI=12,FMT16=18,BDL=24,
    PCM_48K_STEREO=0x11,TAG=1
};
typedef struct {u64 addr;u32 size,flags;} Entry;
typedef struct {
    u32 caps,config;
    u8 link[32],nlinks,selected;
    bool visited,valid,playback;
} Widget;
typedef struct {
    volatile u8 *base;
    volatile u32 *corb;
    volatile u64 *rirb;
    int wp,rp,cn,rn,codec,fg,stream,periods,period_size;
    int adc,input,pin,in_periods,in_size;
    bool microphone,armed;
    Entry *capture;
    bool failed;
    Entry *descriptors;
} Audio;
static Audio dev;
static Widget widgets[256];

#define BYTE(r) (*(volatile u8*)(dev.base+(r)))
#define HALF(r) (*(volatile u16*)(dev.base+(r)))
#define WORD(r) (*(volatile u32*)(dev.base+(r)))
static void reg64(int r,u64 p){WORD(r)=p;WORD(r+4)=p>>32;}
static bool state(int reg,u32 mask,u32 value){
    u64 until=millis()+80;
    do{if((WORD(reg)&mask)==value)return true;relax();}while(millis()<until);
    return false;
}
static int ring_size(int reg){
    u8 b=BYTE(reg);
    int code=b&128?2:b&64?1:0;
    BYTE(reg)=code;
    switch(BYTE(reg)&3){
        case 2:return 256;
        case 1:return 16;
        default:return 2;
    }
}
static bool rings(void){
    BYTE(CCTL)=BYTE(RCTL)=0;reg64(0x70,0);
    if(!state(CCTL,2,0)||!state(RCTL,2,0))return false;
    dev.cn=ring_size(CSIZE);dev.rn=ring_size(RSIZE);
    dev.corb=alloc(1024,128);dev.rirb=alloc(2048,128);
    reg64(CORBL,(u64)dev.corb);
    reg64(RIRBL,(u64)dev.rirb);
    HALF(CWP)=0;HALF(CRP)=0x8000;delay_us(50);HALF(CRP)=0;
    HALF(RWP)=0x8000;HALF(RINTCNT)=1;
    BYTE(RSTS)=5;
    dev.wp=dev.rp=0;
    /* RINTCNT is acknowledged via RIRBSTS. Global IRQs stay disabled. */
    barrier();BYTE(RCTL)=3;BYTE(CCTL)=2;
    return state(RCTL,2,2)&&state(CCTL,2,2);
}
static u32 verb(u32 nid,u32 op,u32 value){
    if(dev.failed||nid>255)return 0;
    dev.wp=(dev.wp+1)%dev.cn;
    dev.corb[dev.wp]=((u32)dev.codec<<28)|(nid<<20)|(op<<8)|value;
    barrier();HALF(CWP)=dev.wp;
    u64 until=millis()+35;
    do{
        int end=HALF(RWP)&255;
        if(end>=dev.rn)break;
        while(dev.rp!=end){
            dev.rp=(dev.rp+1)%dev.rn;
            barrier();
            u64 reply=dev.rirb[dev.rp];
            BYTE(RSTS)=5;
            if(((reply>>32)&31)==(u32)dev.codec)return (u32)reply;
        }
        relax();
    }while(millis()<until);
    dev.failed=true;
    logf_("HDA response timeout\n");
    return 0;
}
static u32 parameter(int nid,int param){return verb(nid,0xf00,param);}
static void connections(int nid){
    Widget *w=widgets+nid;
    if(!(w->caps&(1<<8)))return;
    u32 info=parameter(nid,14);
    int n=info&127,bits=info&128?16:8,group=32/bits;
    u32 data=0;
    for(int i=0;i<n&&w->nlinks<COUNT(w->link);i++){
        if(i%group==0)data=verb(nid,0xf02,i);
        u32 item=data&((1u<<bits)-1);data>>=bits;
        u32 range=1u<<(bits-1);
        int last=item&(range-1);
        if(last>255)break;
        int first=(item&range)&&w->nlinks?w->link[w->nlinks-1]+1:last;
        for(int k=first;k<=last&&w->nlinks<COUNT(w->link);k++)w->link[w->nlinks++]=k;
    }
}
static int path(int nid,int depth){
    Widget *w=widgets+nid;
    if(depth>10||w->visited||!w->valid||(w->caps&(1<<9)))return -1;
    w->visited=true;
    int kind=(w->caps>>20)&15;
    if(kind==0){
        if(!(w->caps&1))return -1;
        u32 pcm=parameter(w->caps&(1<<4)?nid:dev.fg,10);
        return (pcm&(1<<6))&&(pcm&(1<<17))?nid:-1;
    }
    if(kind!=2&&kind!=3&&kind!=4)return -1;
    for(int i=0;i<w->nlinks;i++){
        int converter=path(w->link[i],depth+1);
        if(converter>=0){w->selected=i;return converter;}
    }
    return -1;
}
static void gain(int nid,bool output,int index){
    Widget *w=widgets+nid;
    int amp=(w->caps&(1<<3))?nid:dev.fg;
    u32 caps=parameter(amp,output?18:13);
    int steps=(caps>>8)&127,zero=caps&127;
    verb(nid,0x300,(output?0xb000:0x7000)|((index&15)<<8)|min(steps,zero));
}
static bool route(int pin,int dac){
    for(int nid=pin;;){
        Widget *w=widgets+nid;
        w->playback=true;
        if(w->caps&(1<<10))verb(nid,0x705,0);
        if(w->nlinks>1&&((w->caps>>20)&15)!=2)verb(nid,0x701,w->selected);
        if(w->caps&4)gain(nid,true,0);
        if((w->caps&2)&&nid!=dac)gain(nid,false,w->selected);
        if(nid==dac)break;
        nid=w->link[w->selected];
    }
    u32 caps=parameter(pin,12);
    if(caps&(1<<16))verb(pin,0x70c,2);
    verb(pin,0x707,(caps&8)?0xc0:0x40);
    verb(dac,0x706,TAG<<4);
    verb(dac,0x200,PCM_48K_STEREO);
    return !dev.failed;
}
/* Walk from the ADC backwards to the input pin. Do not retune any
 * selector, mixer or pin already used by the speaker path. A discovered
 * source stays disabled until the user explicitly starts a recording. */
static int input_path(int nid,int type,int depth){
    Widget *w=widgets+nid;
    if(depth>10||w->visited||w->playback||!w->valid||(w->caps&(1<<9)))return -1;
    w->visited=true;
    int kind=(w->caps>>20)&15;
    if(kind==4){
        if((w->config>>30)==1||((w->config>>20)&15)!=(u32)type)return -1;
        return parameter(nid,12)&32?nid:-1;
    }
    if(kind!=2&&kind!=3&&(depth||kind!=1))return -1;
    for(int i=0;i<w->nlinks;i++){
        int pin=input_path(w->link[i],type,depth+1);
        if(pin>=0){w->selected=i;return pin;}
    }
    return -1;
}
static void find_input(int first,int end){
    if(!dev.input)return;
    const int priority[]={10,8}; /* microphone, line in */
    for(int j=0;j<COUNT(priority);j++)for(int i=first;i<end&&!dev.failed;i++){
        Widget *w=widgets+i;
        if(((w->caps>>20)&15)!=1||!(w->caps&1))continue;
        u32 caps=parameter(w->caps&(1<<4)?i:dev.fg,10);
        if(!(caps&(1<<6))||!(caps&(1<<17)))continue;
        for(int k=first;k<end;k++)widgets[k].visited=false;
        int pin=input_path(i,priority[j],0);
        if(pin>0&&!dev.failed){
            dev.adc=i;dev.pin=pin;dev.microphone=!j;
            logf_("HDA input: ADC=%d pin=%d source=%s inactive\n",i,pin,hda_input_name());
            return;
        }
    }
}
static bool function_group(int fg){
    dev.fg=fg;
    verb(fg,0x705,0);delay_us(1000);
    memset(widgets,0,sizeof(widgets));
    u32 nodes=parameter(fg,4);
    int first=(nodes>>16)&255,end=min(256,first+(nodes&255));
    for(int i=first;i<end&&!dev.failed;i++){
        Widget *w=widgets+i;
        w->caps=parameter(i,9);w->valid=true;
        if(((w->caps>>20)&15)==4)w->config=verb(i,0xf1c,0);
        connections(i);
    }
    /* Prefer an internal speaker, then line-out, then headphones. */
    const int order[]={1,0,2};
    for(int j=0;j<COUNT(order);j++)for(int i=first;i<end&&!dev.failed;i++){
        Widget *w=widgets+i;
        if(((w->caps>>20)&15)!=4||((w->config>>20)&15)!=(u32)order[j]||
            (w->config>>30)==1||!(parameter(i,12)&16))continue;
        for(int k=first;k<end;k++)widgets[k].visited=false;
        int dac=path(i,0);
        if(dac>=0&&route(i,dac)){
            find_input(first,end);
            logf_("HDA route: codec=%d fg=%d pin=%d converter=%d\n",dev.codec,fg,i,dac);
            return true;
        }
    }
    return false;
}
static bool find_output(int mask){
    for(int i=0;i<15;i++)if(mask&(1<<i)){
        dev.codec=i;
        u32 id=parameter(0,0),fgs=parameter(0,4);
        if(dev.failed)return false;
        if(!id||id==0xffffffffu)continue;
        logf_("HDA codec: %08x\n",id);
        int start=(fgs>>16)&255,end=min(256,start+(fgs&255));
        for(int n=start;n<end;n++)if((parameter(n,5)&255)==1&&function_group(n))return true;
    }
    return false;
}
static bool stop_stream(int s){
    BYTE(s+CTL)&=~2;
    bool ok=state(s,2,0);
    BYTE(s+STS)=0x1c;
    return ok;
}
void hda_stop(void){stop_stream(dev.stream);}
static bool start_stream(int s,Entry *list,int periods,int size,int tag){
    if(!stop_stream(s))return false;
    BYTE(s+CTL)=1;if(!state(s,1,1))return false;
    BYTE(s+CTL)=0;if(!state(s,1,0))return false;
    BYTE(s+STS)=0x1c;
    HALF(s+FMT16)=PCM_48K_STEREO;
    WORD(s+CBL)=periods*size;
    HALF(s+LVI)=periods-1;
    reg64(s+BDL,(u64)list);
    BYTE(s+2)=tag<<4;
    barrier();BYTE(s+CTL)=2;
    return state(s,2,2);
}
bool hda_start(void){
    return start_stream(dev.stream,dev.descriptors,dev.periods,dev.period_size,TAG);
}
const char *hda_input_name(void){
    if(!dev.adc||dev.failed)return NULL;
    return dev.microphone?"HD Audio · Mikrofon":"HD Audio · Hat girişi";
}
static bool input_enable(bool on){
    if(dev.failed)return false;
    BYTE(RCTL)=3;BYTE(CCTL)=2;
    if(!state(RCTL,2,2)||!state(CCTL,2,2))dev.failed=true;
    if(on){
        for(int nid=dev.adc;;){
            Widget *w=widgets+nid;
            int kind=(w->caps>>20)&15;
            if(w->caps&(1<<10))verb(nid,0x705,0);
            if(w->nlinks>1&&kind!=2&&nid!=dev.pin)verb(nid,0x701,w->selected);
            if(w->caps&4)gain(nid,true,0);
            if(w->caps&2)gain(nid,false,nid==dev.pin?0:w->selected);
            if(nid==dev.pin)break;
            nid=w->link[w->selected];
        }
        u32 caps=parameter(dev.pin,12);
        int bias=dev.microphone?(caps&(1<<12)?4:caps&(1<<9)?1:0):0;
        verb(dev.pin,0x707,0x20|bias);
        verb(dev.adc,0x200,PCM_48K_STEREO);
        verb(dev.adc,0x706,2<<4);
    }else{
        verb(dev.adc,0x706,0);
        verb(dev.pin,0x707,0);
    }
    BYTE(CCTL)=0;BYTE(RCTL)=0;
    return !dev.failed;
}
bool hda_record_stop(void){
    if(!dev.armed)return true;
    bool ok=stop_stream(dev.input);
    if(!input_enable(false))ok=false;
    if(!ok)dev.failed=true;
    dev.armed=false;
    return ok;
}
bool hda_record(i16 *data,int periods,int frames){
    if(!hda_input_name()||dev.armed||periods<2||periods>256)return false;
    if(!dev.capture)dev.capture=alloc(256*sizeof(Entry),128);
    dev.in_periods=periods;dev.in_size=frames*4;
    for(int i=0;i<periods;i++)
        dev.capture[i]=(Entry){(u64)(data+i*frames*2),dev.in_size,0};
    dev.armed=true;
    if(!input_enable(true)||!start_stream(dev.input,dev.capture,periods,dev.in_size,2)){
        hda_record_stop();return false;
    }
    return true;
}
int hda_record_position(void){
    if(!dev.armed||!(BYTE(dev.input)&2)||(BYTE(dev.input+STS)&0x18))return -1;
    u32 b=WORD(dev.input+LPIB);
    if(b>(u32)(dev.in_size*dev.in_periods))return -1;
    return b/dev.in_size%dev.in_periods;
}
int hda_position(void){return WORD(dev.stream+LPIB)/dev.period_size%dev.periods;}
bool hda_init(Pci *p,i16 *audio,int periods,int frames){
    if(!p->bar[0]||(p->bar[0]&1))return false;
    memset(&dev,0,sizeof dev);
    dev.base=map_mmio(p->bar[0],16384);
    if(!dev.base)return false;
    pci_enable(p,false);
    u16 caps=HALF(GCAP);
    if(!(caps&0xf000)||caps==65535)return false;
    dev.stream=SD+((caps>>8)&15)*32;
    dev.input=dev.stream>SD?SD:0;
    WORD(INTCTL)=0;BYTE(CCTL)=0;BYTE(RCTL)=0;
    WORD(GCTL)&=~1u;
    if(!state(GCTL,1,0))return false;
    delay_us(500);
    WORD(GCTL)|=1;
    if(!state(GCTL,1,1))return false;
    delay_us(1500);
    int mask=HALF(STATESTS)&0x7fff;
    if(!mask||!rings()||!find_output(mask)){
        BYTE(CCTL)=0;BYTE(RCTL)=0;
        return false;
    }
    BYTE(CCTL)=0;BYTE(RCTL)=0;
    dev.periods=periods;dev.period_size=frames*4;
    dev.descriptors=alloc(periods*sizeof(Entry),128);
    for(int i=0;i<periods;i++)
        dev.descriptors[i]=(Entry){(u64)(audio+i*frames*2),dev.period_size,0};
    return true;
}
