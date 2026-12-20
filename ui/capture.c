/* The desktop repaints once without the overlay before the capture is
 * taken, so the BMP never contains the selection frame or the cursor. */
#include "apps.h"
#include "bitmap.h"
enum { IDLE, SELECTING, DRAGGING, WRITING };
static int phase,x0,y0;
static Rect pick;
static u64 last;
static void selection(int x,int y){
    pick=box(min(x,x0),min(y,y0),abs_i(x-x0)+1,abs_i(y-y0)+1);
    pick=intersect(pick,SCREEN);
    dirty=true;
}
bool capture_active(void){return phase!=IDLE;}
void capture_request(bool region){
    if((last&&now-last<550)||phase!=IDLE||pointer_buttons)return;
    pressed=(Hit){.owner=OWNER_NONE};
    if(region){
        set_popup(0);
        phase=SELECTING;pick=box(0,0,0,0);
    }else {pick=SCREEN;phase=WRITING;}
    dirty=true;
}
void capture_input(Event e){
    if(phase==WRITING)return;
    if((e.type==EV_KEY&&e.key==KEY_ESC)||(e.type==EV_PRESS&&e.button==2)){
        phase=IDLE;dirty=true;return;
    }
    if(e.type==EV_KEY&&e.key==KEY_ENTER){
        if(phase==SELECTING)pick=SCREEN;
        phase=WRITING;dirty=true;return;
    }
    if(e.type==EV_PRESS&&e.button==1){
        phase=DRAGGING;x0=e.x;y0=e.y;selection(e.x,e.y);
    }
    if(phase==DRAGGING){
        if(e.type==EV_MOVE)selection(e.x,e.y);
        if(e.type==EV_RELEASE&&e.button==1){
            selection(e.x,e.y);
            phase=pick.w<4||pick.h<4?SELECTING:WRITING;
        }
    }
}
static void capture(void){
    last=now;phase=IDLE;dirty=true;
    if(pick.w<1||pick.h<1)return;
    Bitmap header=bitmap_header(pick.w,pick.h);
    if(!fs_store_capacity()&&header.size+1>FS_CAP-state.used){
        toast(S_WARNING,"Yer yetersiz. Daha küçük bir alan seç.");return;
    }
    char title[64];FMT(title,"Ekran %04d-%02d-%02d %02d.%02d.%02d",today.year,today.month,today.day,today.hour,today.minute,today.second);
    int id=fs_unique(FS_PICTURES,NODE_PICTURE,title,".bmp");
    u8 *data=id>=0?fs_staging(header.size):NULL;
    if(!data){
        if(id>=0){fs_trash(id);fs_remove(id);}
        toast(S_WARNING,"Resimler klasöründe yer açılamadı.");return;
    }
    memcpy(data,&header,sizeof header);
    int stride=align_up(pick.w*3,4);
    for(int y=0;y<pick.h;y++){
        const u32 *p=pixels+(pick.y+y)*sw+pick.x;
        u8 *q=data+54+(pick.h-1-y)*stride;
        for(int x=0;x<pick.w;x++){Color c=p[x];*q++=c;*q++=c>>8;*q++=c>>16;}
        memset(q,0,stride-pick.w*3);
    }
    if(!fs_publish_staged(id,header.size)){
        fs_trash(id);fs_remove(id);
        toast(S_WARNING,"Ekran görüntüsü kaydedilemedi.");return;
    }
    clipboard_picture(id);
    logf_("Capture: %dx%d id=%d bytes=%u\n",pick.w,pick.h,id,header.size);
    if(volume&&!fs_save())toast(S_WARNING,"Resim bellekte kaldı. Diske kaydedilemedi.");
    else toast(S_CAPTURE,volume?"Ekran görüntüsü Resimler’e kaydedildi.":"Resimler’e eklendi. Deneme oturumunda bellekte kalır.");
}
void capture_overlay(void){
    if(!phase)return;
    if(phase==WRITING){capture();return;}
    Color shade=0x040d24;
    if(phase==SELECTING){
        fill(SCREEN,shade,93);
        Rect r=box(sw/2-289,sh/10,578,62);
        shadow(r,21,24,72);rounded(r,21,0x0d1b35,237);border(r,21,WHITE,61);
        symbol(S_CAPTURE,r.x+20,cy(r)-11,22,0x73e4ed);
        text(r.x+54,cy(r),B15,WHITE,"Alanı sürükleyerek seç");
        endtext(right(r)-21,cy(r),M14,0xb9c9e4,"Enter   Tüm ekran       Esc   Vazgeç");
        return;
    }
    fill(box(0,0,sw,pick.y),shade,117);
    fill(box(0,bottom(pick),sw,sh-bottom(pick)),shade,117);
    fill(box(0,pick.y,pick.x,pick.h),shade,117);
    fill(box(right(pick),pick.y,sw-right(pick),pick.h),shade,117);
    border(inset(pick,-1),1,WHITE,252);
    border(inset(pick,-2),1,0x4094ff,202);
    char s[42];FMT(s,"%d × %d",pick.w,pick.h);
    int width=tw(B14,s)+32;
    Rect info=box(clamp(cx(pick)-width/2,6,sw-width-6),pick.y>52?pick.y-44:min(sh-40,bottom(pick)+10),width,33);
    rounded(info,10,0x0e1c38,236);
    center(cx(info),cy(info),B14,WHITE,s);
}
