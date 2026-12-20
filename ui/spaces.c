/* Three workspaces share the filesystem, clipboard and desktop shortcuts.
 * Each application owns exactly one movable window. */
#include "apps.h"
enum { ESCAPE=1,CHOOSE,FOCUS,LEFT,RIGHT,PREV,NEXT };
static int hovered,scroll[DESKTOPS],order[DESKTOPS][APP_COUNT],total[DESKTOPS],rows;
static void refresh(void){
    for(int i=0;i<DESKTOPS;i++)total[i]=0;
    for(int j=0;j<APP_SETUP;j++){
        int a=window_by_depth(j);
        if(a<0)break;
        int s=windows[a].space;
        order[s][total[s]++]=a;
    }
}
void spaces_begin(void){
    hovered=active_space;
    refresh();set_popup(POP_SPACES);
}
static void scene(Rect stage,int space){
    blit_image(stage,wall,sw,sh,14);
    Rect prev=clip;
    clip=intersect(clip,inset(stage,4));
    for(int j=total[space]-1;j>=0;j--){
        int a=order[space][j];
        Window *w=windows+a;
        if(w->hidden)continue;
        Rect f=w->frame;
        int h=max(18,f.h*stage.h/sh);
        Rect b=box(stage.x+f.x*stage.w/sw,stage.y+f.y*stage.h/sh,max(26,f.w*stage.w/sw),h);
        shadow(b,6,6,75);
        rounded(b,6,th.panel,255);
        window_preview(a,box(b.x+1,b.y+9,b.w-2,b.h-10),5);
        circle(b.x+6,b.y+5,2,th.accent,255);
        fill(box(b.x+11,b.y+4,min(22,b.w-15),2),th.faint,120);
    }
    rounded(box(cx(stage)-stage.w/5,bottom(stage)-14,stage.w*2/5,10),5,WHITE,83);
    for(int i=0;i<7;i++)circle(cx(stage)+(i-3)*stage.w/20,bottom(stage)-9,3,WHITE,199);
    clip=prev;
}
static void column(Rect col,int s){
    int x=col.x,y=col.y,w=col.w;
    bool active=s==active_space,hot=hovered==s||is_hot(CHOOSE,s);
    Rect head=box(x,y,w,min(187,w*9/16));
    scene(head,s);
    if(active||hot){
        border(inset(head,-3),17,active?th.accent:th.subtle,240);
        border(inset(head,-4),18,active?th.accent:th.subtle,194);
    }
    y=bottom(head)+28;
    char label[64];FMT(label,"Masa %d",s+1);
    text(x+3,y,B16,th.ink,label);
    if(active)circle(x+79,y,4,th.good,255);
    FMT(label,"%d pencere",total[s]);endtext(x+w-3,y,M13,th.subtle,label);
    hit(box(x,col.y,w,head.h+47),CHOOSE,s);
    y+=24;
    rows=max(1,(bottom(col)-y-32)/46);
    scroll[s]=clamp(scroll[s],0,max(0,total[s]-rows));
    for(int i=0;i<rows&&i+scroll[s]<total[s];i++){
        int a=order[s][scroll[s]+i];
        Rect b=box(x,y+i*46,w,41);
        rounded(b,11,is_hot(FOCUS,a)?th.selected:th.card,is_hot(FOCUS,a)?250:184);
        hit(b,FOCUS,a);
        app_icon(apps[a].icon,x+8,b.y+6,29);
        trunc_text(x+45,cy(b),w-116,M13,windows[a].hidden?th.subtle:th.ink,apps[a].name);
        tool(box(right(b)-67,b.y+5,30,31),LEFT,a,S_LEFT,"Önceki masaya taşı",false);
        tool(box(right(b)-35,b.y+5,30,31),RIGHT,a,S_RIGHT,"Sonraki masaya taşı",false);
    }
    if(!total[s]){
        symbol(S_PANELS,cx(col)-13,y+23,26,th.faint);
        center(cx(col),y+71,M14,th.faint,"Açık pencere yok");
    }else if(total[s]>rows){
        int y2=y+rows*46;
        if(scroll[s])tool(box(x,y2,33,32),PREV,s,S_UP,"Önceki",false);
        if(scroll[s]+rows<total[s])tool(box(x+w-33,y2,33,32),NEXT,s,S_DOWN,"Sonraki",false);
        FMT(label,"%d–%d / %d",scroll[s]+1,scroll[s]+rows,total[s]);
        center(cx(col),y2+16,M12,th.subtle,label);
    }
}
void spaces_draw(void){
    refresh();
    owner=OWNER_POP;
    fill(SCREEN,0x06132c,113);
    hit(SCREEN,ESCAPE,0);
    int w=min(sw-40,1088),h=min(sh-64,640),gap=w<880?15:24;
    Rect panel=box((sw-w)/2,(sh-h)/2,w,h);
    shadow(panel,28,38,87);frosted(panel,28,th.dark?0x141e2c:0xeef5ff,169);
    hit(panel,ACTION_BODY,0);
    text(panel.x+26,panel.y+39,H24,th.ink,"Masaüstleri");
    endtext(right(panel)-77,panel.y+40,M13,th.subtle,"Win + Ctrl + ← / →    Masa değiştir");
    tool(box(right(panel)-55,panel.y+21,35,36),ESCAPE,0,S_CLOSE,"Kapat",false);
    int width=(w-54-(DESKTOPS-1)*gap)/DESKTOPS;
    for(int i=0;i<DESKTOPS;i++)column(box(panel.x+27+(width+gap)*i,panel.y+82,width,h-141),i);
    fill(box(panel.x+27,bottom(panel)-53,w-54,1),th.line,246);
    center(cx(panel),bottom(panel)-26,M13,th.subtle,"Bir pencereyi açmak için adına, taşımak için yanındaki oklara tıkla.");
}
static void go(int i){
    if(i>=0&&i<DESKTOPS&&i!=active_space)space_go((active_space+1)%DESKTOPS==i?1:-1,false);
    set_popup(0);
}
void spaces_input(Event e,Hit h){
    if(e.type==EV_KEY){
        if(e.key==KEY_ESC)set_popup(0);
        if(e.key>=KEY_1&&e.key<=KEY_3)go(e.key-KEY_1);
        if(e.key==KEY_LEFT)hovered=(hovered+DESKTOPS-1)%DESKTOPS;
        if(e.key==KEY_RIGHT||e.key==KEY_TAB)hovered=(hovered+1)%DESKTOPS;
        if(e.key==KEY_ENTER)go(hovered);
        if(e.key==KEY_UP||e.key==KEY_DOWN)scroll[hovered]+=e.key==KEY_UP?-1:1;
        dirty=true;
    }
    if(e.type==EV_SCROLL){
        int width=min(sw-40,1088);
        int s=clamp((e.x-(sw-width)/2)*DESKTOPS/width,0,DESKTOPS-1);
        scroll[s]+=e.scroll;dirty=true;
    }
    if(e.type!=EV_RELEASE||e.button!=1||h.owner!=OWNER_POP)return;
    switch(h.action){
        case ESCAPE:set_popup(0);break;
        case CHOOSE:go(h.index);break;
        case FOCUS:set_popup(0);focus_window(h.index);break;
        case LEFT:case RIGHT:move_to_space(h.index,h.action==RIGHT?1:-1);break;
        case PREV:case NEXT:scroll[h.index]+=(h.action==PREV?-1:1)*rows;break;
    }
    dirty=true;
}
