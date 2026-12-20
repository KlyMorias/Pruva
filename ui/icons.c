/* Original two-layer app artwork. Only the subject is stored in the
 * resource pack. The base, reflection, contrast and dynamic calendar /
 * clock are composed for the current size, material and background. */
#include "desktop.h"
typedef struct { int layer;Color top,bottom; } Badge;
static const Badge badges[ASSET_COUNT]={
    [I_RECORDER]={D_RECORDER,0x333649,0x070919},
    [I_WRITER]={D_WRITER,0x92beff,0x3642af},
    [I_PAPER]={D_PAPER,0xff8468,0xb81532},
    [I_VIDEO]={D_MOVIE,0x5554d2,0x120c48},
    [I_ARCHIVE]={D_ARCHIVE,0xc68a58,0x87502e},
    [I_FILES]={D_FILES,0x54caff,0x0754d6},
    [I_WEB]={D_WEB,0xf9ffff,0x8ccdf8},
    [I_NOTES]={D_NOTES,0xffe99e,0xfea123},
    [I_PHOTOS]={D_PHOTOS,0xe9fffc,0x66bde8},
    [I_PAINT]={D_PAINT,0xcc98ff,0x58309e},
    [I_CALENDAR]={D_CALENDAR,0xffb2a3,0xea354c},
    [I_CALC]={D_CALC,0x617081,0x172333},
    [I_CLOCK]={D_CLOCK,0x394e61,0x09111a},
    [I_MUSIC]={D_MUSIC,0xff6c77,0xd40b50},
    [I_TABLE]={D_TABLE,0x52dda4,0x008659},
    [I_TERMINAL]={D_TERMINAL,0x42566c,0x061522},
    [I_GAMES]={D_GAMES,0x9585fa,0x4930ad},
    [I_GUIDE]={D_GUIDE,0x54baf6,0x1e4cb4},
    [I_MONITOR]={D_MONITOR,0x3f6f79,0x0c1d2e},
    [I_ORBIT]={D_ORBIT,0x55458e,0x0a0629},
    [I_PLAYER]={D_PLAYER,0x7095ff,0x4a30ab},
    [I_SAND]={D_SAND,0x8fe9ec,0x135f81},
    [I_SETTINGS]={D_SETTINGS,0xf0f4fb,0x7f94ab},
    [I_SETUP]={D_SETUP,0x45cceb,0x0751ba},
    [I_STUDIO]={D_STUDIO,0x5774f4,0x23227e},
    [I_TRANSFER]={D_TRANSFER,0x46d7cd,0x05748d},
    [I_DISK]={D_DISK,0x6ca7db,0x1e3c64},
    [I_DOC]={D_DOC,0x7ab5ef,0x2e6298},
    [I_TRASH]={D_TRASH,0x91a7b7,0x354c69},
    [I_LAUNCH]={D_LAUNCH,0x479def,0x14336f},
};
static bool light_backdrop(Rect r){
    Rect q=intersect(inset(r,r.w/5),clip);
    if(!q.w||!q.h)return !th.dark;
    int sum=0,n=0;
    for(int y=q.y;y<bottom(q);y+=max(1,q.h/5))
        for(int x=q.x;x<right(q);x+=max(1,q.w/5)){
            Color c=pixels[y*sw+x];
            sum+=((c>>16)*54+((c>>8)&255)*183+(c&255)*19)>>8;n++;
        }
    return sum>n*151;
}
static void hand(int x,int y,int pos,int len,int weight,Color ink){
    static const int sin60[]={0,27,53,79,104,128,150,171,190,207,222,234,243,250,255,256};
    int a=pos%60,b=a%30;
    int sx=sin60[min(b,30-b)]*(a<30?1:-1);
    int sy=sin60[abs_i(b-15)]*(a>=15&&a<45?1:-1);
    segment(x,y,x+(sx*len+128)/256,y+(sy*len+128)/256,weight,ink);
}
static void live_mark(int id,Rect b,int tone){
    int s=b.w;
    Color ink=tone<0?0xfafdff:0x192437;
    if(id==I_CALENDAR&&s>=22){
        int font=s>=72?B28:s>=60?B24:s>=53?B22:s>=46?B20:s>=39?B17:s>=32?B14:B11;
        char d[6];FMT(d,"%d",max(1,today.day));
        center(cx(b),b.y+(s*60+50)/100,font,ink,d);
    }else if(id==I_CLOCK){
        int x=cx(b),y=cy(b),weight=s<32?1:s>=58?4:2;
        hand(x,y,today.hour%12*5+today.minute/12,s*21/100,weight,ink);
        hand(x,y,today.minute,s*31/100,weight,ink);
        Color mark=tone?ink:0xf35433;
        if(prefs.seconds)hand(x,y,today.second,s*35/100,1,mark);
        circle(x,y,max(1,s/24),mark,255);
    }
}
void icon_style(int id,int x,int y,int size,int style){
    Rect r=box(x,y,size,size);
    if(size<=0||id<0||id>=ASSET_COUNT||!intersect(clip,r).w||!intersect(clip,r).h)return;
    Badge b=badges[id];
    if(id==I_PRUVA||!b.layer||size<20){
        symbol(id,x,y,size,th.dark?0xd8efff:th.accent);return;
    }
    int rad=max(5,(size*27+50)/100);
    int tone=0;
    if(style==ICON_CLEAR){
        /* The ink flips for the actual pixels beneath this individual
         * icon. A bright document can sit on a dark desktop and vice versa. */
        bool bright=light_backdrop(r);
        tone=bright?-2:2;
        glass_surface(r,rad,bright?0xf8fcff:0x8ad6ed,bright?47:22,GLASS_CLEAR);
        border(inset(r,1),rad-1,WHITE,38);
        border(r,rad,bright?0x213e5c:WHITE,bright?57:65);
    }else{
        if(style==ICON_BLACK){b.top=0x373b42;b.bottom=0x06080b;tone=1;}
        if(style==ICON_WHITE){b.top=WHITE;b.bottom=0xcad4e2;tone=-1;}
        /* A single raised silhouette. The top and lower rims catch
         * different amounts of light, also on monochrome surfaces. */
        gradient(r,rad,b.top,b.bottom);
        Rect old=clip;
        clip=intersect(old,box(x,y,size,size/2));
        border(r,rad,WHITE,style==ICON_WHITE?228:142);
        clip=intersect(old,box(x,y+size/2,size,size-size/2));
        border(r,rad,0x051024,style==ICON_BLACK?202:50);
        clip=old;
        if(size>=34)border(inset(r,1),rad-1,WHITE,28);
    }
    artwork(b.layer,x,y,size,tone);
    live_mark(id,r,tone);
}
void app_icon(int id,int x,int y,int size){
    icon_style(id,x,y,size,prefs.icon_style);
}
