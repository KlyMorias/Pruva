/* Shared USB class logic. The host controllers provide DMA schedules,
 * but do not interpret keystrokes or construct SCSI requests. */
#include "usb_device.h"

bool usb_mouse,usb_keyboard;
u32 usb_media_epoch;
static int keyboards,pointers;
/* Aggregate pressed state across multiple interfaces and devices. A key
 * remains down until the last keyboard holding it has been released. */
static u16 held[256],button[3];
static int buttons(void){return (!!button[0])|(!!button[1]<<1)|(!!button[2]<<2);}
static bool repeats(int k){
    return k<KEY_CAPS||(k>=KEY_DELETE&&k<=KEY_UP)||k==KEY_QUIETER||k==KEY_LOUDER||
        k==KEY_BRIGHTER||k==KEY_DIMMER;
}
static void update_keys(UsbInput *h,const HidState *s){
    if(!memcmp(s->key,h->old.key,sizeof s->key))return;
    /* Apply changed modifiers first so the corresponding letter has the
     * correct modifier state. Release the old non-modifiers before making
     * new ones, even when the reporting device reorders its key array. */
    for(int stage=0;stage<3;stage++){
        int first=stage?4:KEY_LCTRL,last=stage?KEY_LCTRL:KEY_RMETA+1;
        for(int i=first;i<last;i++){
            bool down=hid_down(s,i);
            if(down==hid_down(&h->old,i)||(stage==1&&down)||(stage==2&&!down))continue;
            if(!down){
                if(h->repeat==i)h->repeat=0;
                if(held[i]&&!--held[i])key_change(i,false);
            }else{
                if(!held[i]++)key_change(i,true);
                if(repeats(i)){h->repeat=i;h->next_repeat=millis()+480;}
            }
        }
    }
}
static void update_pointer(UsbInput *h,HidState *s){
    int before=buttons();
    for(int i=0;i<3;i++)if((s->buttons^h->old.buttons)&(1<<i)){
        if(s->buttons&(1<<i))button[i]++;
        else if(button[i])button[i]--;
    }
    int down=buttons();
    if(s->pad){
        int x=0,y=0;
        if(s->touch&&!h->old.touch){
            h->move_x=h->move_y=h->travel=h->scroll=0;
            h->contact_time=millis();
        }else if(s->touch&&h->old.touch){
            int dx=s->x-h->old.x,dy=s->y-h->old.y;
            h->travel=min(65536,h->travel+abs_i(dx)+abs_i(dy));
            if(s->contacts>=2||h->old.contacts>=2){
                h->travel=65536;
                if(s->contacts>=2&&h->old.contacts>=2){
                    h->scroll+=dy;s->wheel+=h->scroll/860;h->scroll%=860;
                }
            }else if(abs_i(dx)<8192&&abs_i(dy)<8192){
                h->move_x+=dx;h->move_y+=dy;
                x=h->move_x/22;y=h->move_y/31;h->move_x%=22;h->move_y%=31;
            }
        }else if(!s->touch&&h->old.touch&&!before&&!down&&h->travel<620&&
                 millis()-h->contact_time<220){
            pointer_move(0,0,1,0,false);
            pointer_move(0,0,0,0,false);
        }
        if(down||s->contacts>1)h->travel=65536;
        if(x||y||before!=down||s->wheel)pointer_move(x,y,down,s->wheel,false);
    }else if(s->move&&s->absolute){
        int x=s->x*(int)boot->width/32768,y=s->y*(int)boot->height/32768;
        pointer_move(x,y,down,s->wheel,true);
    }else if(s->move||before!=down||s->wheel){
        pointer_move(s->move?s->x:0,s->move?s->y:0,down,s->wheel,false);
    }
}
void usb_input_open(UsbInput *h,int kind,HidLayout *layout){
    int flags=layout?hid_capabilities(layout):kind==1?HID_KEYS:kind==2||kind==3||kind==PEN_PARTNER?HID_POINTER:0;
    *h=(UsbInput){.kind=kind,.layout=layout,.flags=flags};
    if(flags&HID_KEYS)keyboards++;
    if(flags&(HID_POINTER|HID_SCREEN|HID_PAD))pointers++;
    usb_keyboard=keyboards>0;usb_mouse=pointers>0;
}
void usb_input_report(UsbInput *h,const u8 *p,int n){
    if(!p||n<=0||!h->flags)return;
    HidState s={0};
    if(h->layout){
        if(!hid_decode(h->layout,p,n,&s))return;
    }else if(h->kind==1&&n>=8){
        for(int i=0;i<8;i++)if(p[0]&(1<<i))hid_press(&s,KEY_LCTRL+i);
        for(int i=2;i<8;i++){
            if(p[i]&&p[i]<4)return;
            if(p[i]>=4&&p[i]<=KEY_QUIETER)hid_press(&s,p[i]);
        }
    }else if(h->kind==PEN_PARTNER&&n>=7&&p[0]==2){
        int x=p[1]|p[2]<<8,y=p[3]|p[4]<<8;
        if(x>5040||y>3780)return;
        s.move=s.absolute=true;
        s.x=x*32767/5040;s.y=y*32767/3780;
        s.buttons=(p[5]&0x40?2:0)|(p[5]&0x20?4:(i8)p[6]>-80?1:0);
    }else if((h->kind==2||(h->kind==PEN_PARTNER&&n<=4))&&n>=3){
        s.move=true;s.x=(i8)p[1];s.y=(i8)p[2];s.buttons=p[0]&7;s.wheel=n>=4?-(i8)p[3]:0;
    }else if(h->kind==3&&n>=5){
        s.move=s.absolute=true;s.x=p[1]|p[2]<<8;s.y=p[3]|p[4]<<8;
        s.buttons=p[0]&7;s.wheel=n>=6?-(i8)p[5]:0;
    }else return;
    update_keys(h,&s);
    if(h->flags&(HID_POINTER|HID_PAD|HID_SCREEN))update_pointer(h,&s);
    h->old=s;
}
void usb_input_close(UsbInput *h){
    HidState clear={0};
    update_keys(h,&clear);
    if(h->flags&HID_KEYS)keyboards--;
    if(h->flags&(HID_POINTER|HID_SCREEN|HID_PAD)){update_pointer(h,&clear);pointers--;}
    page_release(h->layout);
    *h=(UsbInput){0};usb_keyboard=keyboards>0;usb_mouse=pointers>0;
}
void usb_input_repeat(UsbInput *h,u64 now){
    if(h->repeat&&now>=h->next_repeat){
        h->next_repeat=now+40;key_change(h->repeat,true);
    }
}
int usb_interfaces(const u8 *data,int total,int speed,Interface out[4],bool tablet){
    if(total<9||total>4096||data[0]!=9||data[1]!=2||(data[2]|data[3]<<8)!=total)return 0;
    int n=0,kind=0,number=0,report_bytes=0;
    for(int i=0;i+2<=total&&n<4;){
        const u8 *p=data+i;int len=p[0];
        if(len<2||i+len>total)break;
        if(p[1]==4&&len>=9){
            kind=0;number=p[2];report_bytes=0;
            if(!p[3]&&p[5]==9&&speed<=3)kind=4;
            if(!p[3]&&p[5]==3){
                if(p[6]==1&&(p[7]==1||p[7]==2))kind=p[7];
                else if(p[6]<=1&&p[7]==0)kind=tablet?3:5;
            }
        }
        if(p[1]==0x21&&kind&&kind!=4&&len>=9){
            for(int j=0;j<p[5]&&9+j*3<=len;j++)if(p[6+j*3]==0x22){
                int bytes=p[7+j*3]|p[8+j*3]<<8;
                if(bytes>=6&&bytes<=4096)report_bytes=bytes;
                break;
            }
        }
        if(p[1]==5&&len>=7&&kind&&(p[2]&128)&&(p[2]&15)&&(p[3]&3)==3){
            u16 size=(p[4]|p[5]<<8)&2047;
            if(size&&size<=1024&&(kind!=5||report_bytes))out[n++]=(Interface){number,kind,p[2]&15,p[6],size,report_bytes};
            kind=0;
        }
        i+=len;
    }
    return n;
}
bool usb_bot_pipes(const u8 *b,int total,int *in,int *out,int *rsize,int *tsize){
    if(total<9||total>4096||b[0]!=9||b[1]!=2||(b[2]|b[3]<<8)!=total)return false;
    int rx=0,tx=0;bool storage=false;
    for(int i=0;i+2<=total;){
        const u8 *p=b+i;
        int n=p[0];if(n<2||n+i>total)break;
        if(p[1]==4&&n>=9){
            storage=!p[3]&&p[5]==8&&p[6]==6&&p[7]==0x50;
            rx=tx=0;
        }
        if(storage&&p[1]==5&&n>=7&&(p[3]&3)==2&&(p[2]&15)){
            int num=p[2]&15,size=(p[4]|p[5]<<8)&2047;
            if(!size||size>1024)return false;
            if(p[2]&128){rx=num;*rsize=size;}
            else{tx=num;*tsize=size;}
            if(rx&&tx)break;
        }
        i+=n;
    }
    if(!rx||!tx)return false;
    *in=rx;*out=tx;return true;
}
void usb_bot_start(UsbBot *b,void *context,BulkTransfer io){
    if(!b->bounce)b->bounce=alloc(65536,65536);
    if(!b->headers)b->headers=alloc(128,128);
    b->io=io;b->context=context;b->ready=true;usb_media_epoch++;
}
void usb_bot_stop(UsbBot *b){
    if(b->ready){b->ready=false;usb_media_epoch++;}
}
bool usb_bulk_read(void *arg,const u8 *cmd,int len,void *dst,u32 bytes){
    UsbBot *p=arg;
    if(!p||!p->ready||!p->context||!cmd||len<6||len>16||bytes>65536||(!dst&&bytes))return false;
    switch(cmd[0]){
        case 0x00:case 0x03:case 0x12:case 0x25:case 0x28:case 0x88:break;
        case 0x9e:if(cmd[1]!=0x10)return false;break;
        default:return false;
    }
    u8 *cbw=p->headers,*csw=p->headers+64;
    memset(cbw,0,31);memset(csw,0,13);
    memcpy(cbw,"USBC",4);p->tag++;
    memcpy(cbw+4,&p->tag,4);memcpy(cbw+8,&bytes,4);
    cbw[12]=0x80;cbw[14]=len;memcpy(cbw+15,cmd,len);
    if(p->io(p->context,false,cbw,31)!=31)return false;
    int got=bytes?p->io(p->context,true,p->bounce,bytes):0;
    if(got<0)return false;
    if(p->io(p->context,true,csw,13)!=13||memcmp(csw,"USBS",4)||memcmp(csw+4,&p->tag,4))return false;
    if(csw[12]||(u32)got!=bytes)return false;
    if(bytes)memcpy(dst,p->bounce,bytes);
    return true;
}

