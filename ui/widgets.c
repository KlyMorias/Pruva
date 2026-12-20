#include "ui.h"
#include "fs.h"
Theme th;
int owner;
u64 now;
bool dirty=true;
Date today;
Hit hover={.owner=OWNER_NONE},pressed={.owner=OWNER_NONE};
static Hit hits[1152];static int nhits;
const char *months[12]={"Ocak","Şubat","Mart","Nisan","Mayıs","Haziran","Temmuz","Ağustos","Eylül","Ekim","Kasım","Aralık"};
const char *days[7]={"Pazartesi","Salı","Çarşamba","Perşembe","Cuma","Cumartesi","Pazar"};
const Color accents[6]={0x15628f,0x5c4aa1,0xa43661,0xb24823,0x087565,0x405367};
void theme_set(bool dark,int index){
    Color accent=accents[clamp(index,0,5)];
    th=dark?(Theme){0x1b2026,0x161b21,0x242b33,0x20272f,0x11171d,0x313c46,0x39424b,0xf1f5f9,0xbac6d3,0x91a2b3,accent,WHITE,0,0xff8590,0x58e5b3,true}
        :(Theme){0xfcfdfe,0xf1f4f7,WHITE,0xf6f8fa,0xedf1f4,0xe2e9ef,0xd9e1e7,0x132130,0x435367,0x5a6b80,accent,WHITE,0,0xca3250,0x008868,false};
    if(prefs.contrast){
        th.panel=th.card=dark?0x07090e:WHITE;
        th.ink=dark?WHITE:0x010408;
        th.subtle=dark?0xeef7ff:0x122237;
        th.faint=dark?0xcee6ff:0x314051;
        th.line=dark?0x849bb3:0x697585;
        th.hover=dark?0x34485c:0xd2e1ec;
    }
    th.selected=mix(th.panel,accent,dark?112:26);
    dirty=true;
}
void ui_begin(void){owner=OWNER_DESKTOP;nhits=0;clip=SCREEN;}
void ui_end(void){hover=find_hit(pointer_x,pointer_y);clip=SCREEN;}
void tip(Rect r,int act,int param,const char *hint){
    if(repainting||nhits>=COUNT(hits))return;
    r=intersect(clip,r);
    if(r.w&&r.h)hits[nhits++]=(Hit){r,owner,act,param,hint};
}
void hit(Rect r,int a,int p){tip(r,a,p,NULL);}
Hit find_hit(int x,int y){
    for(int i=nhits-1;i>=0;i--)if(inside(hits[i].r,x,y))return hits[i];
    return (Hit){.owner=OWNER_NONE};
}
bool is_hot(int a,int p){return owner==hover.owner&&hover.action==a&&hover.index==p;}
bool is_down(int a,int p){return owner==pressed.owner&&pressed.action==a&&pressed.index==p;}
void label_icon(Rect r,int sym,int font,Color c,const char *s){
    int size=font_size(font)+4,w=tw(font,s)+(sym?size+(*s?8:0):0),x=cx(r)-w/2;
    if(sym){symbol(sym,x,cy(r)-size/2,size,c);x+=size+8;}
    text(x,cy(r),font,c,s);
}
/* Controls float above the already filtered window. A narrow keyline
 * preserves the silhouette on a blank white sheet of paper. */
void liquid_control(Rect r,int rad,bool hot){
    if(glass_finish==GLASS_SOLID){
        rounded(r,rad,hot?th.hover:th.card,255);
        border(r,rad,th.line,252);
        return;
    }
    Color tint=th.dark?0x1c2b3a:0xffffff;
    shadow(r,rad,hot?10:6,hot?43:27);
    frosted(r,rad,tint,hot?th.dark?86:232:th.dark?108:135);
    if(hot)rounded(r,rad,th.dark?WHITE:th.accent,th.dark?22:13);
    border(r,rad,th.dark?0x081421:0x183959,th.dark?76:37);
    if(th.dark)border(inset(r,1),rad-1,WHITE,22);
}
void btn(Rect r,int a,int p,const char *s,int sym,bool primary,bool disabled){
    int rad=min(r.h/2,19);
    bool hot=is_hot(a,p)&&!disabled;
    bool down=is_down(a,p)&&hot;
    Color col;
    if(primary&&!disabled){
        Color shade=down?mix(th.accent,0x000a12,47):hot?mix(th.accent,WHITE,18):th.accent;
        gradient(r,rad,mix(shade,WHITE,21),mix(shade,0x081931,17));border(r,rad,0x091c30,49);
        border(inset(r,1),rad-1,WHITE,27);
        col=WHITE;
    }else if(!disabled&&glass_finish!=GLASS_SOLID&&r.h>=32){
        liquid_control(r,rad,hot);
        if(down)rounded(r,rad,th.accent,31);
        col=th.ink;
    }else{
        rounded(r,rad,disabled?th.field:hot?th.hover:th.card,disabled||hot?255:205);
        border(r,rad,th.line,230);
        col=disabled?th.faint:th.ink;
    }
    label_icon(r,sym,B14,col,s);
    if(!disabled)hit(r,a,p);
}
void tool(Rect r,int a,int p,int sym,const char *hint,bool active){
    if(active||is_hot(a,p))rounded(r,r.h/2,active?th.selected:th.hover,237);
    int s=min(20,r.h-10);
    symbol(sym,cx(r)-s/2,cy(r)-s/2,s,active&&!th.dark?th.accent:th.ink);
    tip(r,a,p,hint);
}
void toggle(Rect r,int a,int p,bool on){
    Rect t=box(right(r)-43,cy(r)-12,43,24);
    rounded(t,12,on?th.accent:th.dark?0x516077:0xbac5d6,255);
    circle(t.x+(on?31:12),cy(t),9,WHITE,255);
    hit(r,a,p);
}
void chip(Rect r,int a,int p,const char *label,bool active){
    if(active||is_hot(a,p))rounded(r,r.h/2,active?th.card:th.hover,237);
    if(active)border(r,r.h/2,th.line,224);
    center(cx(r),cy(r),active?B14:M14,active?th.ink:th.subtle,label);
    hit(r,a,p);
}
void avatar(int x,int y,int rad,const char *name){
    circle(x,y,rad,th.accent,255);
    char initial[6]={0};u32 c=utf8_next(&name);
    if(c>='a'&&c<='z')c-=32;
    if(c)utf8_write(initial,c);
    center(x,y,rad>=30?B26:rad>=19?B18:B14,WHITE,initial);
}
void card(Rect r,int rad){rounded(r,rad,th.card,222);border(r,rad,th.line,157);}
void focus_ring(Rect r,int rad){border(inset(r,-3),rad+3,th.accent,255);border(inset(r,-4),rad+4,th.accent,160);}
void panel(Rect r,int rad,bool active){
    shadow(r,rad,active?34:20,active?72:50);
    frosted(r,rad,th.panel,th.dark?183:194);
}
void splash(int progress){
    if(!progress){
        fill(SCREEN,0x09151e,255);
        icon(I_PRUVA,sw/2-43,sh/2-81,86);
        center(sw/2,sh/2+35,B32,WHITE,"Pruva");
    }
    Rect r=box(sw/2-76,sh/2+104,152,4);
    rounded(r,2,0x233340,255);r.w=r.w*clamp(progress,1,100)/100;rounded(r,2,0xc3e5f4,255);
    present(progress?box(sw/2-80,sh/2+101,160,10):SCREEN);
}
