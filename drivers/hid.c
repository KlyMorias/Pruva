/* USB HID 1.11 short items. Resolve data offsets at enumeration time.
 * All state is per interface and all offsets are checked again against
 * the actual length of the interrupt transfer. Malformed or unsupported
 * collections remain inert. */
#include "hid.h"

enum { REPORTS=12, FIELDS=320, USAGES=128, PUSH=8, COLLECTIONS=16 };
enum { DESKTOP=1,KEYBOARD=7,BUTTON=9,CONSUMER=12,DIGITIZER=13 };
enum { F_KEY=1,F_KEYS,F_BUTTON,F_X,F_Y,F_WHEEL,F_TIP,F_CONTACTS,F_MEDIA };
#define USAGE(page,id) (((u32)(page)<<16)|(id))
typedef struct {
    int lo,hi;
    u16 offset,usage,last;
    u8 kind,bits,report,relative;
    u16 count;
} Field;
typedef struct {
    HidState held;
    int id,bits,flags;
    bool x,y,rel,tip;
} Report;
struct HidLayout {
    Report reports[REPORTS];
    Field fields[FIELDS];
    int nreports,nfields,capabilities;
    bool tagged;
};
typedef struct {u32 page,bits,count,id;int low,high;} Global;
typedef struct {u32 list[USAGES],first,last;int n;bool range;} Local;
static int sign(u32 value,int bits){
    if(!bits||bits==32)return (int)value;
    u32 high=1u<<(bits-1);
    return (int)((value^high)-high);
}
static int report(HidLayout *m,int id){
    for(int i=0;i<m->nreports;i++)if(m->reports[i].id==id)return i;
    if(m->nreports>=REPORTS)return -1;
    m->reports[m->nreports].id=id;
    return m->nreports++;
}
static int application(u32 id){
    switch(id){
        case USAGE(DESKTOP,1):case USAGE(DESKTOP,2):return HID_POINTER;
        case USAGE(DESKTOP,6):case USAGE(DESKTOP,7):return HID_KEYS;
        case USAGE(CONSUMER,1):return HID_MEDIA;
        case USAGE(DIGITIZER,1):case USAGE(DIGITIZER,2):case USAGE(DIGITIZER,4):return HID_SCREEN;
        case USAGE(DIGITIZER,5):return HID_PAD;
        default:return 0;
    }
}
static bool valid_key(u32 id){
    return (id>=4&&id<=KEY_QUIETER)||(id>=KEY_LCTRL&&id<=KEY_RMETA);
}
static u8 media_key(u32 usage){
    switch(usage){
        case 0xe2:return KEY_MUTE;
        case 0xe9:return KEY_LOUDER;
        case 0xea:return KEY_QUIETER;
        case 0x6f:return KEY_BRIGHTER;
        case 0x70:return KEY_DIMMER;
        case 0xb0:case 0xb1:case 0xcd:return KEY_PLAY_PAUSE;
        case 0xb5:return KEY_SONG_NEXT;
        case 0xb6:return KEY_SONG_PREVIOUS;
        case 0x224:return KEY_BROWSER_BACK;
        case 0x225:return KEY_BROWSER_FORWARD;
        default:return 0;
    }
}
static u32 usage(const Local *l,u32 i){
    if(i<(u32)l->n)return l->list[i];
    if(l->range){
        if(l->last<l->first||(l->last>>16)!=(l->first>>16))return 0;
        i-=l->n;
        return i>l->last-l->first?l->last:l->first+i;
    }
    return l->n?l->list[l->n-1]:0;
}
static bool inputs(HidLayout *m,Global g,const Local *l,int app,u32 flags,int packet){
    if(!g.bits||g.bits>32||!g.count||g.count>8192)return false;
    int index=report(m,g.id);
    if(index<0)return false;
    Report *r=m->reports+index;
    int base=r->bits;
    r->bits+=g.count*g.bits;
    if(r->bits>8*(packet-(g.id!=0)))return false;
    if(!app||(flags&1))return true; /* Constant padding */
    if(g.count>1024||g.low>g.high)return false;
    bool variable=flags&2,relative=flags&4;
    for(u32 i=0;i<(variable?g.count:1);i++){
        u32 code=usage(l,i),page=code>>16,id=code&65535;
        Field f={.report=index,.lo=g.low,.hi=g.high,.relative=relative,.bits=g.bits,
            .offset=base+g.bits*i,.usage=id,.count=1};
        if(!variable){
            if(!l->range||l->n||g.count>256||g.low<0||!code)continue;
            if(page==KEYBOARD&&app==HID_KEYS){f.kind=F_KEYS;r->flags|=HID_KEYS;}
            else if(page==CONSUMER&&(app==HID_KEYS||app==HID_MEDIA)){f.kind=F_MEDIA;r->flags|=HID_MEDIA;}
            else continue;
            f.last=l->last&65535;f.count=g.count;
        }else if(app==HID_KEYS&&page==KEYBOARD&&valid_key(id)){
            f.kind=F_KEY;r->flags|=HID_KEYS;
        }else if((app==HID_MEDIA||app==HID_KEYS)&&page==CONSUMER&&media_key(id)){
            f.kind=F_KEY;f.usage=media_key(id);r->flags|=HID_MEDIA;
        }else if(app&(HID_POINTER|HID_PAD|HID_SCREEN)){
            if(page==BUTTON&&id>=1&&id<=5)f.kind=F_BUTTON;
            else if(page==DESKTOP&&(id==0x30||id==0x31)){
                if(!relative&&g.low==g.high)return false;
                if((id==0x30&&r->x)||(id==0x31&&r->y))continue; /* first contact */
                if((r->x||r->y)&&r->rel!=relative)return false;
                r->rel=relative;
                if(id==0x30){f.kind=F_X;r->x=true;}
                else {f.kind=F_Y;r->y=true;}
            }else if(page==DESKTOP&&id==0x38&&relative)f.kind=F_WHEEL;
            else if(page==DIGITIZER&&id==0x42&&!r->tip){f.kind=F_TIP;r->tip=true;}
            else if(page==DIGITIZER&&id==0x54)f.kind=F_CONTACTS;
            else continue;
            r->flags|=app;
        }else continue;
        if(m->nfields>=FIELDS)return false;
        m->fields[m->nfields++]=f;
    }
    return true;
}
static bool descriptor(HidLayout *m,const u8 *data,int length,int packet){
    Global g={0},history[PUSH];
    Local local={0};
    int app[COLLECTIONS+1]={0},depth=0,stack=0;
    for(int pos=0;pos<length;){
        u8 prefix=data[pos++];
        int n=prefix&3,type=(prefix>>2)&3,tag=prefix>>4;
        if(prefix==0xfe){
            if(length-pos<2||data[pos]>length-pos-2)return false;
            pos+=data[pos]+2;continue;
        }
        if(n==3)n=4;
        if(n>length-pos)return false;
        u32 value=0;
        for(int j=0;j<n;j++)value|=(u32)data[pos++]<<(8*j);
        if(type==1){
            switch(tag){
                case 0:if(value>65535)return false;g.page=value;break;
                case 1:g.low=sign(value,8*n);break;
                case 2:g.high=g.low<0?sign(value,8*n):(int)value;break;
                case 7:g.bits=value;break;
                case 8:if(!value||value>255)return false;g.id=value;m->tagged=true;break;
                case 9:g.count=value;break;
                case 10:if(stack>=PUSH)return false;history[stack++]=g;break;
                case 11:if(!stack)return false;g=history[--stack];break;
            }
        }else if(type==2){
            u32 u=n==4?value:USAGE(g.page,value);
            switch(tag){
                case 0:if(local.n>=USAGES)return false;local.list[local.n++]=u;break;
                case 1:local.first=u;local.range=true;break;
                case 2:local.last=u;break;
            }
        }else if(!type){
            if(tag==10){
                if(depth>=COLLECTIONS)return false;
                app[depth+1]=value==1?application(usage(&local,0)):app[depth];
                depth++;
            }else if(tag==12){
                if(!depth)return false;
                depth--;
            }else if(tag==8&&(!depth||!inputs(m,g,&local,app[depth],value,packet)))return false;
            local=(Local){0};
        }
    }
    if(depth||stack||!m->nfields)return false;
    for(int i=0;i<m->nreports;i++){
        Report *r=m->reports+i;
        if(m->tagged&&!r->id)return false;
        if(r->x!=r->y)return false;
        if((r->flags&(HID_SCREEN|HID_PAD))&&(!r->x||!r->tip||r->rel))r->flags=0;
        m->capabilities|=r->flags;
    }
    return m->capabilities!=0;
}
HidLayout *hid_parse(const u8 *data,int length,int packet){
    if(!data||length<6||length>4096||packet<1||packet>1024)return NULL;
    HidLayout *m=page_acquire(sizeof *m);
    if(!m)return NULL;
    memset(m,0,sizeof *m);
    if(!descriptor(m,data,length,packet)){page_release(m);return NULL;}
    return m;
}
int hid_capabilities(const HidLayout *m){return m?m->capabilities:0;}

static int extract(const u8 *data,const Field *f,int i){
    int pos=f->offset+i*f->bits;
    u32 n=0;
    for(int j=0;j<f->bits;j++)n|=(u32)((data[(pos+j)/8]>>((pos+j)&7))&1)<<j;
    return f->lo<0?sign(n,f->bits):(int)n;
}
static int axis(const Field *f,int v){
    if(f->relative)return clamp(v,-32767,32767);
    i64 span=(i64)f->hi-f->lo;
    return (int)((((i64)clamp(v,f->lo,f->hi)-f->lo)*32767+span/2)/span);
}
bool hid_decode(HidLayout *m,const u8 *data,int length,HidState *out){
    if(!m||!data||!out||length<1||length>1024)return false;
    int id=0;
    if(m->tagged){id=*data++;length--;}
    int index=0;
    while(index<m->nreports&&m->reports[index].id!=id)index++;
    if(index==m->nreports)return false;
    Report *r=m->reports+index;
    if(!r->flags||r->bits>length*8)return false;
    HidState s={.move=r->x,.absolute=r->x&&!r->rel,.pad=!!(r->flags&HID_PAD)};
    for(int k=0;k<m->nfields;k++){
        const Field *f=m->fields+k;
        if(f->report!=index)continue;
        if((int)f->offset+f->count*f->bits>length*8)return false;
        if(f->kind==F_KEYS||f->kind==F_MEDIA){
            for(int i=0;i<f->count;i++){
                int v=extract(data,f,i);
                if(v<f->lo||v>f->hi)continue;
                u32 usage=f->usage+(u32)(v-f->lo);
                if(usage>f->last)continue;
                if(f->kind==F_MEDIA)usage=media_key(usage);
                if(usage&&usage<4)return false; /* keep state on rollover */
                if(valid_key(usage)||(f->kind==F_MEDIA&&usage))hid_press(&s,usage);
            }
            continue;
        }
        int v=extract(data,f,0);
        switch(f->kind){
            case F_KEY:if(v)hid_press(&s,f->usage);break;
            case F_BUTTON:
                if(v&&f->usage<=3)s.buttons|=1u<<(f->usage-1);
                if(v&&f->usage>=4)hid_press(&s,f->usage==4?KEY_BROWSER_BACK:KEY_BROWSER_FORWARD);
                break;
            case F_X:s.x=axis(f,v);break;
            case F_Y:s.y=axis(f,v);break;
            case F_WHEEL:s.wheel=-clamp(v,-64,64);break;
            case F_TIP:s.touch=v!=0;break;
            case F_CONTACTS:s.contacts=clamp(v,0,32);break;
        }
    }
    if(r->flags&HID_SCREEN){
        if(s.touch)s.buttons|=1;
        else if(!s.x&&!s.y)s.move=false;
    }
    /* A keyboard may put its media keys and letters in different report
     * IDs. An update changes only the state for the matching ID. */
    r->held=s;
    for(int k=0;k<m->nreports;k++)if(k!=index){
        const HidState *other=&m->reports[k].held;
        for(int j=0;j<COUNT(s.key);j++)s.key[j]|=other->key[j];
        s.buttons|=other->buttons;
    }
    *out=s;return true;
}
