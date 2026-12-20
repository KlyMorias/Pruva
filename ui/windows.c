#include "desktop.h"
const AppInfo apps[APP_COUNT]={
    [APP_FILES]={"Dosyalar","klasör belgeler indirilenler dosya yöneticisi",I_FILES,864,548,625,420},
    [APP_WEB]={"Pusula","web internet tarayıcı ağ",I_WEB,872,583,620,430},
    [APP_NOTES]={"Notlar","metin yazı belge editör",I_NOTES,790,530,608,415},
    [APP_PHOTOS]={"Galeri","fotoğraf resim duvar kağıdı",I_PHOTOS,856,560,620,410},
    [APP_PAINT]={"Çizim","boya tuval kalem",I_PAINT,798,570,652,425},
    [APP_CALENDAR]={"Takvim","etkinlik plan tarih gün tekrarla ics takvim anımsatıcı",I_CALENDAR,864,563,640,420},
    [APP_CALC]={"Hesap Makinesi","matematik hesap",I_CALC,354,514,322,411},
    [APP_MUSIC]={"Müzik","ses melodi piyano",I_MUSIC,652,455,594,410},
    [APP_CLOCK]={"Saat","zaman kronometre sayaç",I_CLOCK,550,415,486,378},
    [APP_SHEET]={"Tablolar","cetvel hesap çizelge hücreler tablo csv tsv xlsx ods excel",I_TABLE,924,558,618,385},
    [APP_TERM]={"Terminal","komut konsol sistem kabuk",I_TERMINAL,742,464,526,350},
    [APP_GAME]={"Rota","oyun bulmaca taşlar",I_GAMES,526,554,448,420},
    [APP_ORBIT]={"Yörünge","gezegen dünya güneş uzay gökbilim",I_ORBIT,850,526,610,392},
    [APP_SAND]={"Kumsal","kum su oyun simülasyon deney",I_SAND,852,527,610,392},
    [APP_TRANSFER]={"Aktarım","usb bellek dosya içe dışa paylaşım",I_TRANSFER,765,557,607,423},
    [APP_PLAYER]={"Dalga","mp3 flac wav pcm ses çalar müzik dinle",I_PLAYER,763,497,609,410},
    [APP_STUDIO]={"Atölye","uygulama program paket yazılım geliştir pva sdk",I_STUDIO,855,562,620,422},
    [APP_MONITOR]={"Sistem İzleyici","görev yöneticisi performans donanım bellek işlemci",I_MONITOR,793,545,637,451},
    [APP_ARCHIVE]={"Arşiv","zip sıkıştır dosya paket arşiv aç çıkar",I_ARCHIVE,768,524,620,412},
    [APP_SETTINGS]={"Ayarlar","kişiselleştir tema klavye ekran boyut imleç ölçek kontrast erişilebilirlik ses sistem profil hesaplar kullanıcı parola güvenlik kilit yedek kurtarma depolama simgeler cam şeffaf renkli ikonlar",I_SETTINGS,848,574,676,439},
    [APP_GUIDE]={"Kılavuz","yardım başlangıç kısayollar hakkında",I_GUIDE,764,528,628,412},
    [APP_PAPER]={"Sayfa","pdf belge okuyucu sayfa yazdır baskı",I_PAPER,950,658,638,422},
    [APP_VIDEO]={"Perde","video film sinema mjpeg avi oynatıcı",I_VIDEO,920,600,608,407},
    [APP_RECORDER]={"Ses Kaydı","mikrofon ses kaydet wav kayıt diktafon",I_RECORDER,795,517,626,414},
    [APP_WRITER]={"Yazı","docx odt word belge kelime yazı makale metin",I_WRITER,974,692,650,413},
    [APP_SETUP]={"Pruva’yı Kur","kurulum yükle disk",I_SETUP,0,0,0,0}
};
Window windows[APP_COUNT];
static int stack[APP_COUNT],count,drag_id=-1,drag_type,dx,dy;
static Rect origin;
static u64 title_click;
static int title_app=-1;
static u32 minimized[DESKTOPS];
int active_space;
static int space_direction;
static u64 space_start;
static u64 opening[APP_COUNT];
static u64 preview_time[APP_COUNT];
enum { PREVIEW_W=208,PREVIEW_H=124 };
static Color *previews[APP_COUNT];
static bool preview_ready[APP_COUNT];
static void thumbnail(int a,Rect r);
char clipboard[32768];

int dock_height(void){return sh<700||sw<1000||prefs.compact_dock?66:84;}
int desk_bottom(void){return sh-dock_height()-(sh<700?9:18);}
static Rect workspace(void){return box(6,TOPBAR+6,sw-12,desk_bottom()-TOPBAR-9);}
int foreground(void){
    for(int i=count-1;i>=0;i--){int a=stack[i];if(!windows[a].hidden&&windows[a].space==active_space)return a;}
    return -1;
}
Rect content(int app){
    Rect w=windows[app].frame;
    return box(w.x+1,w.y+TITLE,w.w-2,w.h-TITLE-1);
}
static void remove_order(int a){
    for(int i=0;i<count;i++)if(stack[i]==a){
        for(int j=i;j<count-1;j++)stack[j]=stack[j+1];
        count--;return;
    }
}
void focus_window(int a){
    if(a<0||a>=APP_COUNT||!windows[a].open)return;
    if(windows[a].space!=active_space){
        space_direction=windows[a].space>active_space?1:-1;
        active_space=windows[a].space;space_start=now;
    }
    minimized[active_space]&=~(1u<<a);
    if(windows[a].hidden)opening[a]=now;
    remove_order(a);stack[count++]=a;windows[a].hidden=false;dirty=true;
}
void hide_window(int a){
    if(a<0||a>=APP_COUNT||!windows[a].open)return;
    windows[a].hidden=true;dirty=true;
}
void close_app(int a){
    if(a<0||a>=APP_COUNT||!windows[a].open)return;
    if(!app_end(a))return;
    remove_order(a);windows[a].open=false;preview_ready[a]=false;minimized[windows[a].space]&=~(1u<<a);dirty=true;
    if(drag_id==a)drag_id=-1;
    logf_("Window closed: %s\n",apps[a].name);
}
void launch(int a,int arg){
    if(a<0||a>=APP_COUNT)return;
    set_popup(POP_CLOSED);
    if(a==APP_SETUP){open_setup();return;}
    Window *w=&windows[a];
    bool fresh=!w->open;
    if(fresh){
        Rect area=workspace();int width=min(area.w,apps[a].w),h=min(area.h,apps[a].h);
        int local=0;for(int i=0;i<count;i++)if(windows[stack[i]].space==active_space)local++;
        int off=(local%5)*24;
        int x=clamp((sw-width)/2+off,area.x,right(area)-width);
        int y=clamp(cy(area)-h/2+off,area.y,bottom(area)-h);
        *w=(Window){.frame=box(x,y,width,h),.open=true,.space=active_space};opening[a]=now;
    }
    focus_window(a);
    if(fresh||arg>=0)app_begin(a,arg);
    logf_("Window open: %s arg=%d\n",apps[a].name,arg);
}
void maximize(int a){
    if(a<0||a>=APP_COUNT)return;
    Window *w=&windows[a];
    if(w->maximized){w->frame=w->restore;w->maximized=false;w->snapped=false;}
    else{
        if(!w->snapped)w->restore=w->frame;
        w->frame=workspace();w->maximized=true;w->snapped=false;
    }
    dirty=true;
}
static Rect snap_rect(int a,int side){
    Rect s=workspace();
    s.w=min(s.w,max((s.w-6)/2,apps[a].minw));
    if(side>0)s.x=sw-6-s.w;
    return s;
}
void snap(int a,int side){
    if(a<0||a>=APP_COUNT)return;
    Window *w=&windows[a];
    if(!w->snapped&&!w->maximized)w->restore=w->frame;
    w->frame=snap_rect(a,side);w->snapped=true;w->maximized=false;dirty=true;
}
static Rect fit(Rect r,int old_w,int old_h){
    Rect area=workspace();
    int x=cx(r)*sw/old_w,y=cy(r)*sh/old_h;
    r.w=min(r.w,area.w);r.h=min(r.h,area.h);
    r.x=clamp(x-r.w/2,area.x,right(area)-r.w);r.y=clamp(y-r.h/2,area.y,bottom(area)-r.h);
    return r;
}
void resize_windows(int old_w,int old_h){
    for(int a=0;a<APP_COUNT;a++)if(windows[a].open){
        Window *w=windows+a;
        if(w->maximized||w->snapped)w->restore=fit(w->restore,old_w,old_h);
        if(w->maximized)w->frame=workspace();
        else if(w->snapped)w->frame=snap_rect(a,w->frame.x<=6?-1:1);
        else w->frame=fit(w->frame,old_w,old_h);
        preview_ready[a]=false;opening[a]=0;
    }
    drag_id=-1;space_start=0;
}
int window_by_depth(int j){return j>=0&&j<count?stack[count-1-j]:-1;}
void move_to_space(int a,int dir){
    if(a<0||a>=APP_SETUP||!windows[a].open)return;
    Window *w=windows+a;
    minimized[w->space]&=~(1u<<a);w->space=(w->space+dir+DESKTOPS)%DESKTOPS;
    w->hidden=false;dirty=true;
    logf_("Window moved: %s space=%d\n",apps[a].name,w->space+1);
}
void space_go(int dir,bool move){
    if(drag_id>=0||pointer_buttons)return;
    int a=foreground(),prev=active_space;
    active_space=(active_space+dir+DESKTOPS)%DESKTOPS;
    if(move&&a>=0){
        minimized[prev]&=~(1u<<a);
        windows[a].space=active_space;focus_window(a);
    }
    space_direction=dir;space_start=now;dirty=true;title_app=-1;
    logf_("Desktop: %d moved=%d front=%d\n",active_space+1,move?a:-1,foreground());
}
void toggle_desktop(void){
    if(foreground()>=0){
        minimized[active_space]=0;
        for(int i=0;i<count;i++){
            Window *w=windows+stack[i];if(w->space==active_space&&!w->hidden){w->hidden=true;minimized[active_space]|=1u<<stack[i];}
        }
    }else{
        for(int i=0;i<count;i++)if(minimized[active_space]&(1u<<stack[i]))windows[stack[i]].hidden=false;
        minimized[active_space]=0;
    }
    dirty=true;
}
static void title_button(Rect r,int action,int sym,const char *hint){
    bool h=is_hot(action,0);bool close=action==ACTION_CLOSE;
    if(h)rounded(r,16,close?0xe95262:th.hover,255);
    symbol(sym,cx(r)-8,cy(r)-8,16,close&&h?WHITE:th.subtle);
    tip(r,action,0,hint);
}
static void draw_window(int a,bool front){
    owner=a;
    Window *w=windows+a;Rect r=w->frame;int x=r.x,y=r.y;
    int radius=w->maximized?13:21;
    shadow(r,radius,front?35:20,front?85:48);
    frosted(r,radius,th.dark?0x111821:0xf5f9ff,front?(th.dark?158:171):(th.dark?185:205));
    hit(r,ACTION_BODY,0);
    Rect head=box(x,y,r.w,TITLE);
    hit(head,ACTION_TITLE,0);
    Color ink=front?th.ink:th.subtle;
    Rect controls=box(right(r)-123,y+7,111,34);
    liquid_control(controls,17,false);
    app_icon(apps[a].icon,x+17,y+11,26);
    text(x+52,y+24,B15,ink,apps[a].name);
    title_button(box(right(r)-122,y+8,34,32),ACTION_HIDE,S_MINIMIZE,"Küçült");
    title_button(box(right(r)-84,y+8,34,32),ACTION_MAX,w->maximized?S_RESTORE:S_MAXIMIZE,w->maximized?"Önceki boyut":"Büyüt");
    title_button(box(right(r)-46,y+8,34,32),ACTION_CLOSE,S_CLOSE,"Kapat");
    fill(box(x+1,y+TITLE-1,r.w-2,1),th.faint,48);
    Rect body=content(a);clip=intersect(body,SCREEN);
    if(a!=APP_SETTINGS&&a!=APP_NOTES&&a!=APP_GUIDE&&a!=APP_FILES&&a!=APP_STUDIO)
        window_paper(body,0);
    if(front&&!opening[a]&&!space_start&&drag_id<0)animation_backdrop(a,body);
    app_draw(a,body);
    clip=SCREEN;
    if(!w->maximized){
        Rect grip=box(right(r)-17,bottom(r)-17,16,16);
        hit(grip,ACTION_GRIP,0);
        if(is_hot(ACTION_GRIP,0)){
            segment(grip.x+1,grip.y+11,grip.x+11,grip.y+1,2,th.faint);
            segment(grip.x+6,grip.y+12,grip.x+12,grip.y+6,2,th.faint);
        }
    }
    border(r,radius,WHITE,th.dark?44:106);
}
/* A short ease-out entrance moves the actual window and its hit areas
 * together. There is no extra full-screen buffer or scaling of glyphs. */
static int ease(u64 start,int duration,int distance){
    if(!start||prefs.reduce_motion||now<start||now-start>=(u64)duration)return 0;
    int t=duration-(int)(now-start);
    return (distance*t*t)/(duration*duration);
}
void windows_tick(void){
    if(space_start){dirty=true;if(!ease(space_start,174,53))space_start=0;}
    for(int i=0;i<count;i++){
        int a=stack[i];
        if(opening[a]){dirty=true;if(!ease(opening[a],162,22))opening[a]=0;}
    }
}
void window_paper(Rect r,int side){
    Rect old=clip;
    clip=intersect(old,box(r.x+side,r.y,r.w-side,r.h));
    rounded(box(r.x,r.y-20,r.w,r.h+20),20,th.panel,glass_finish==GLASS_SOLID?255:212);
    clip=old;
}
void draw_windows(void){
    int front=foreground();
    for(int i=0;i<count;i++){
        int a=stack[i];if(windows[a].hidden||windows[a].space!=active_space)continue;
        if(front>=0&&windows[front].maximized&&front!=a)continue;
        Rect saved=windows[a].frame;
        if(drag_id<0&&!popup&&!pointer_buttons){
            windows[a].frame=offset(saved,space_direction*ease(space_start,174,53),ease(opening[a],162,22));
        }
        draw_window(a,front==a);
        if(!preview_ready[a]||now-preview_time[a]>=180||popup==POP_SPACES||popup==POP_SWITCH){
            thumbnail(a,content(a));preview_time[a]=now;
        }
        windows[a].frame=saved;
    }
    if(drag_id>=0&&drag_type==ACTION_TITLE&&
       (pointer_x<6||pointer_x>=sw-6||pointer_y<TOPBAR)){
        Rect rect=pointer_y<TOPBAR?workspace():snap_rect(drag_id,pointer_x<6?-1:1);
        rounded(rect,18,th.accent,58);border(rect,18,WHITE,195);
    }
}
void windows_move(Event e){
    if(drag_id<0){
        if(pressed.owner>=0&&windows[pressed.owner].open&&pressed.action>0)app_input(pressed.owner,e,pressed);
        return;
    }
    int a=drag_id;
    Window *w=windows+a;
    Rect area=workspace();
    int mx=e.x-dx,my=e.y-dy;
    if(drag_type==ACTION_TITLE){
        if(w->maximized||w->snapped){
            if(abs_i(mx)<3&&abs_i(my)<3)return;
            int at=(dx-origin.x)*w->restore.w/origin.w;
            origin=w->restore;origin.x=dx-at;origin.y=dy-20;
            w->maximized=w->snapped=false;
        }
        w->frame=origin;
        w->frame.x=clamp(origin.x+mx,-origin.w+166,sw-166);
        w->frame.y=clamp(origin.y+my,TOPBAR,desk_bottom()-TITLE);
    }else{
        w->snapped=false;
        w->frame.w=clamp(origin.w+mx,apps[a].minw,max(apps[a].minw,right(area)-origin.x));
        w->frame.h=clamp(origin.h+my,apps[a].minh,max(apps[a].minh,bottom(area)-origin.y));
    }
    dirty=true;
}
bool windows_release(Event e){
    if(drag_id<0)return false;
    int a=drag_id;drag_id=-1;dirty=true;
    if(drag_type==ACTION_TITLE){
        bool moved=abs_i(e.x-dx)>3||abs_i(e.y-dy)>3;
        if(moved){
            if(e.y<TOPBAR&&!windows[a].maximized)maximize(a);
            else if(e.x<6||e.x>=sw-6)snap(a,e.x<6?-1:1);
        }else{
            if(a==title_app&&now-title_click<380){maximize(a);title_app=-1;}
            else{title_click=now;title_app=a;}
        }
    }
    return true;
}
void windows_event(Event e,Hit h){
    int a=h.owner;
    if(a<0||a>=APP_COUNT||!windows[a].open)return;
    if(e.type==EV_PRESS){
        focus_window(a);
        if((h.action==ACTION_TITLE||h.action==ACTION_GRIP)&&e.button==1){
            drag_id=a;drag_type=h.action;dx=e.x;dy=e.y;origin=windows[a].frame;return;
        }
    }
    if(e.type==EV_RELEASE&&e.button==1){
        switch(h.action){
            case ACTION_CLOSE:close_app(a);return;
            case ACTION_HIDE:hide_window(a);return;
            case ACTION_MAX:maximize(a);return;
        }
    }
    app_input(a,e,h);
}

static int switching[APP_COUNT],switch_count,switch_index;
void switch_windows(int direction){
    if(!count)return;
    if(popup!=POP_SWITCH){
        switch_count=0;
        for(int j=count-1;j>=0;j--)if(windows[stack[j]].space==active_space&&!windows[stack[j]].hidden)switching[switch_count++]=stack[j];
        for(int j=count-1;j>=0;j--)if(windows[stack[j]].space==active_space&&windows[stack[j]].hidden)switching[switch_count++]=stack[j];
        if(!switch_count)return;
        switch_index=foreground()<0?(direction>0?-1:0):0;
        set_popup(POP_SWITCH);
    }
    switch_index=(switch_index+switch_count+direction)%switch_count;
    dirty=true;
}
void switch_pick(int index){
    set_popup(0);
    if(index<0)index=switch_index;
    if(index>=0&&index<switch_count)focus_window(switching[index]);
}
/* Capture after an app has painted but before higher windows, menus or
 * tooltips. Preserve the last unobscured preview while minimized. */
static void thumbnail(int a,Rect r){
    if(r.x<0||r.y<0||right(r)>sw||bottom(r)>sh)return;
    if(!previews[a])previews[a]=alloc(PREVIEW_W*PREVIEW_H*4,64);
    Color *p=previews[a];
    int w=min(PREVIEW_W,PREVIEW_H*r.w/r.h),h=max(1,w*r.h/r.w);
    for(int i=0;i<PREVIEW_W*PREVIEW_H;i++)p[i]=th.field;
    int ox=(PREVIEW_W-w)/2,oy=(PREVIEW_H-h)/2;
    int sx=r.w*65536/max(1,w),sy=r.h*65536/max(1,h);
    for(int y=0;y<h;y++){
        Color *top=pixels+(r.y+((y*sy+sy/4)>>16))*sw+r.x;
        Color *bot=pixels+(r.y+((y*sy+sy*3/4)>>16))*sw+r.x;
        Color *dst=p+(y+oy)*PREVIEW_W+ox;
        for(int x=0;x<w;x++){
            int a=(x*sx+sx/4)>>16,b=(x*sx+sx*3/4)>>16;
            dst[x]=mix(mix(top[a],top[b],128),mix(bot[a],bot[b],128),128);
        }
    }
    preview_ready[a]=true;
}
void window_preview(int a,Rect r,int radius){
    if(preview_ready[a])blit_image(r,previews[a],PREVIEW_W,PREVIEW_H,radius);
    else{
        rounded(r,radius,th.card,255);
        int side=min(36,min(r.w,r.h));
        if(side>0)app_icon(apps[a].icon,cx(r)-side/2,cy(r)-side/2,side);
    }
}
void draw_switcher(int action){
    if(!switch_count)return;
    owner=OWNER_POP;
    int cols=min(switch_count,sw<1040?4:5);
    int rows=(switch_count+cols-1)/cols;
    int cellw=min(232,(sw-95)/cols);
    int cellh=min(cellw*3/5+41,(sh-122)/rows);
    int w=cellw*cols+30,h=rows*cellh+30;
    Rect r=box((sw-w)/2,(sh-h)/2,w,h);
    fill(SCREEN,0x060e24,80);
    shadow(r,23,28,92);
    frosted(r,27,th.dark?0x131c28:0xf0f6ff,154);
    border(r,23,WHITE,135);hit(r,ACTION_BODY,0);
    for(int i=0;i<switch_count;i++){
        int a=switching[i];
        Rect b=box(r.x+18+(i%cols)*cellw,r.y+18+(i/cols)*cellh,cellw-6,cellh-6);
        bool on=i==switch_index;
        rounded(b,15,on?th.accent:th.card,on||is_hot(action,i)?255:200);
        app_icon(apps[a].icon,b.x+11,b.y+8,23);
        trunc_text(b.x+42,b.y+20,b.w-52,B14,on?WHITE:th.ink,apps[a].name);
        Rect inner=box(b.x+7,b.y+38,b.w-14,b.h-45);
        rounded(inner,10,th.field,255);
        if(preview_ready[a]){
            int pw=min(inner.w,inner.h*PREVIEW_W/PREVIEW_H);
            int ph=pw*PREVIEW_H/PREVIEW_W;
            blit_image(box(cx(inner)-pw/2,cy(inner)-ph/2,pw,ph),previews[a],PREVIEW_W,PREVIEW_H,8);
        }else app_icon(apps[a].icon,cx(inner)-18,cy(inner)-18,36);
        hit(b,action,i);
    }
}
