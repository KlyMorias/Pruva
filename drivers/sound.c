#include "sound.h"
#include "hda.h"
#include "platform.h"
#include "io.h"
#include "pci.h"
#include "fs.h"

/* AC'97 PCM out. Descriptor lengths count 16-bit samples, not bytes.
 * An optional PC speaker fallback works without a codec. */
enum {RATE=48000,FRAMES=1024,PERIODS=32,LEAD=4};
typedef struct PACK {u32 addr;u16 samples,control;} Buffer;
static Buffer *list;
static i16 *audio;
static int end_index;
static u16 bus,mixer;
static bool streaming,hd;
static u32 phase,increment,frame,remaining;
static u64 stop_at,drain_until;
static PcmSource pcm[2];
static bool any_source(void){return pcm[0]||pcm[1];}
static int gain=32768;

static bool ac97(Pci *p){
    if(p->vendor!=0x8086||!(p->bar[0]&1)||!(p->bar[1]&1))return false;
    switch(p->device){
        case 0x2415:case 0x2425:case 0x2445:case 0x2485:case 0x24c5:case 0x24d5:case 0x266e:case 0x27de:break;
        default:return false;
    }
    pci_enable(p,true);
    u16 mix=p->bar[0]&~3u,b=p->bar[1]&~3u;
    out32(b+0x2c,2);delay_us(8000);
    u64 until=millis()+250;
    while(!(in32(b+0x30)&256)){if(millis()>until)return false;relax();}
    out16(mix,0);delay_us(3000);
    out16(mix+2,0x0303);out16(mix+4,0x0404);out16(mix+0x18,0x0808);
    out8(b+0x1b,0);out8(b+0x1b,2);delay_us(200);
    list=alloc(PERIODS*sizeof(Buffer),64);audio=alloc(PERIODS*FRAMES*4,4096);
    for(int i=0;i<PERIODS;i++)list[i]=(Buffer){(u32)(u64)(audio+i*FRAMES*2),FRAMES*2,0x4000};
    out32(b+0x10,(u32)(u64)list);
    mixer=mix;bus=b;return true;
}
const char *sound_name(void){return hd?"HD Audio stereo":bus?"AC’97 stereo":"PC hoparlörü";}
void sound_init(void){
    for(int i=0;i<pci_count;i++)if(pci[i].cl==4&&pci[i].sub==1&&ac97(pci+i))break;
    if(!bus){
        for(int i=0;i<pci_count&&!hd;i++)if(pci[i].cl==4&&pci[i].sub==3){
            if(!audio)audio=alloc(PERIODS*FRAMES*4,4096);
            hd=hda_init(pci+i,audio,PERIODS,FRAMES);
        }
    }
    logf_("Audio: %s\n",sound_name());
}
static void fill_period(int idx){
    i16 *out=audio+idx*FRAMES*2;
    /* Mix independent player and movie streams. UI tones and the master
     * gain are applied once to the combined output below. */
    i16 second[FRAMES*2];
    bool written=false;
    for(int i=0;i<COUNT(pcm);i++)if(pcm[i]){
        if(!pcm[i](written?second:out,FRAMES)){
            pcm[i]=NULL;
            drain_until=millis()+((LEAD+1)*FRAMES*1000+RATE-1)/RATE;
        }
        if(written)for(int j=0;j<FRAMES*2;j++)out[j]=clamp(out[j]+second[j],-32768,32767);
        written=true;
    }
    if(!written)memset(out,0,FRAMES*4);
    int target=master_level()*32768/100;
    if(!remaining&&gain==32768&&gain==target)return;
    int previous=gain;
    for(int i=0;i<FRAMES;i++){
        int sample=0;
        if(remaining){
            /* Add the octave quietly to a triangle. A short attack and
             * release avoid discontinuities at both ends of each note. */
            int v=(int)(phase>>16);
            int a=abs_i(v-32768)-16384;
            int b=abs_i(((2*v)&65535)-32768)-16384;
            int amp=min(256,min((int)frame,(int)remaining));
            sample=(a*4+b)*amp/(9*256);
            frame++;remaining--;phase+=increment;
        }
        /* Ramp one buffer to prevent zipper noise on live slider changes. */
        gain=previous+(target-previous)*(i+1)/FRAMES;
        out[0]=clamp(out[0]+sample,-32768,32767)*gain/32768;
        out[1]=clamp(out[1]+sample,-32768,32767)*gain/32768;
        out+=2;
    }
}
static void stop_device(void){
    if(hd){hda_stop();streaming=false;}
    else if(bus){out8(bus+0x1b,0);out8(bus+0x1b,2);streaming=false;}
    else speaker_stop();
    drain_until=0;
}
void sound_quiet(void){
    stop_at=0;remaining=0;
    if(!any_source()&&!drain_until)stop_device();
}
void sound_tick(void){
    if(!stop_at&&!any_source()&&!drain_until)return;
    u64 time=millis();
    if(prefs.muted){pcm[0]=pcm[1]=NULL;drain_until=0;sound_quiet();return;}
    if(time>=drain_until)drain_until=0;
    if(time>=stop_at){stop_at=0;remaining=0;}
    if(!stop_at&&!any_source()&&!drain_until){stop_device();return;}
    if(!streaming)return;
    int current=hd?hda_position():in8(bus+0x14)&31;
    if(hd&&((end_index-current)&31)>LEAD){
        /* On a late UI frame restart ahead of the current HDA descriptor. */
        end_index=current;
    }
    while(((end_index-current)&31)<LEAD){
        end_index=(end_index+1)&31;fill_period(end_index);
        barrier();if(bus)out8(bus+0x15,end_index);
    }
}
static void start_device(void){
    if(!streaming){
        gain=master_level()*32768/100;
        if(bus){out8(bus+0x1b,2);delay_us(80);out32(bus+0x10,(u32)(u64)list);}
        if(hd)memset(audio,0,FRAMES*PERIODS*4);
        for(int i=0;i<=LEAD;i++)fill_period(i);
        end_index=LEAD;barrier();
        if(bus){out8(bus+0x15,end_index);out8(bus+0x1b,1);streaming=true;}
        else streaming=hda_start();
    }
    sound_tick();
}

bool sound_pcm_ready(void){return hd||bus;}
u32 sound_queued(void){
    if(!streaming)return 0;
    int pos=hd?hda_position():in8(bus+0x14)&31;
    int n=(end_index-pos)&31;
    return n<=LEAD?(n+1)*FRAMES:0;
}
static bool bind(int slot,PcmSource source){
    if(source&&(!sound_pcm_ready()||prefs.muted))return false;
    if(!pcm[slot^1]&&(pcm[slot]||drain_until))stop_device();
    pcm[slot]=source;
    if(!any_source()&&!stop_at)return true;
    if(hd||bus)start_device();
    if(!streaming)pcm[slot]=NULL;
    return streaming;
}
bool sound_stream(PcmSource source){return bind(0,source);}
bool sound_video(PcmSource source){return bind(1,source);}
void sound_play(int hz,int ms){
    if(prefs.muted||!master_level()||hz<25||hz>12000||ms<1){sound_quiet();return;}
    stop_at=millis()+ms;
    if(!bus&&!hd){tone(hz);return;}
    phase=0;increment=((u64)hz<<32)/RATE;remaining=(u32)ms*48;frame=0;
    start_device();
}

/* Capture never shares a buffer with the output stream. The ring remains
 * pinned for the life of the controller, including after a stop timeout.
 * A late consumer gets an error instead of an unnoticed splice. */
static struct {
    i16 *ring;
    Buffer *table;
    int next,count;
    u64 advanced;
    bool running,failed;
} input;
const char *sound_input_name(void){
    if(input.failed)return NULL;
    return hd?hda_input_name():bus?"AC’97 · Mikrofon":NULL;
}
static bool ac_stop_input(void){
    out8(bus+11,0);
    u64 t=millis()+50;
    while(!(in16(bus+6)&1)){if(millis()>t)return false;relax();}
    out8(bus+11,2);delay_us(160);
    out16(bus+6,0x1c);
    out16(mixer+0x1c,0x8000);
    return true;
}
bool sound_record_end(void){
    if(!input.running)return !input.failed;
    bool ok=hd?hda_record_stop():ac_stop_input();
    input.running=false;
    if(!ok)input.failed=true;
    barrier();
    memset(input.ring,0,input.count*CAPTURE_FRAMES*4);
    logf_("Capture DMA: stopped ok=%d\n",ok);
    return ok;
}
bool sound_record_begin(void){
    if(!sound_input_name()||input.running)return false;
    input.next=0;input.count=hd?64:32;
    int bytes=input.count*CAPTURE_FRAMES*4;
    if(!input.ring)input.ring=alloc(bytes,4096);
    memset(input.ring,0,bytes);
    if(hd){
        if(!hda_record(input.ring,input.count,CAPTURE_FRAMES))return false;
    }else{
        if(!ac_stop_input()){input.failed=true;return false;}
        if(!input.table)input.table=alloc(sizeof(Buffer)*32,128);
        for(int i=0;i<32;i++)
            input.table[i]=(Buffer){(u32)(u64)(input.ring+i*CAPTURE_FRAMES*2),CAPTURE_FRAMES*2,0};
        /* Select microphone for both channels, 5 steps of input gain (7.5 dB).
         * Do not unmute the monitor path to the speakers. */
        out16(mixer+0x1a,0);out16(mixer+0x1c,0x0505);
        barrier();out32(bus,(u32)(u64)input.table);
        out8(bus+5,31);out8(bus+11,1);
    }
    input.running=true;
    input.advanced=millis();
    logf_("Capture DMA: start 48000 Hz device=%s\n",sound_input_name());
    return true;
}
int sound_record_read(i16 *stereo){
    if(!input.running||!stereo)return -1;
    int pos=hd?hda_record_position():in8(bus+4)&31;
    u64 t=millis();
    if(pos<0||(!hd&&(in16(bus+6)&0x15))||
       t-input.advanced>(u32)(input.count-2)*CAPTURE_FRAMES/48){
        logf_("Capture DMA: position=%d delay=%u ms\n",pos,(u32)(t-input.advanced));
        sound_record_end();
        return -1;
    }
    if(pos==input.next)return 0;
    barrier();
    memcpy(stereo,input.ring+input.next*CAPTURE_FRAMES*2,CAPTURE_FRAMES*4);
    barrier();
    if(!hd)out8(bus+5,input.next);
    input.next=(input.next+1)%input.count;
    input.advanced=t;
    return CAPTURE_FRAMES;
}
