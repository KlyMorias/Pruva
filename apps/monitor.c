/* Metrics are sampled without allocating memory. "Busy" is wall-time
 * outside cpu_idle() on the processor running the desktop and scheduler. */
#include "apps.h"
#include "parallel.h"
#include "pci.h"
#include "sound.h"
#include "network.h"
#include "task.h"
enum { SAMPLES=45, PAGE=1,GO,STOP,TRACK };
static u64 last_sample,last_idle,last_frames;
static int cpu[SAMPLES],redraws,samples;
static int page,offset_rows,rows,total,picked;
static int winlist[APP_COUNT];
static bool have_baseline;
static int windows_list(void){
    int n=0;
    for(int i=0;i<APP_SETUP;i++)if(windows[i].open)winlist[n++]=i;
    return n;
}
void monitor_begin(int arg){
    page=clamp(arg,0,2);offset_rows=picked=0;
    logf_("Monitor: overview, %d PCI functions\n",pci_count);
}
void monitor_tick(void){
    if(now-last_sample<1000&&have_baseline)return;
    u64 idle=cpu_idle_ms();
    if(have_baseline&&now>last_sample){
        u64 ms=now-last_sample,stop=idle-last_idle;
        memmove(cpu,cpu+1,(SAMPLES-1)*sizeof(int));
        cpu[SAMPLES-1]=stop>=ms?0:100-(int)((stop*100+ms/2)/ms);
        redraws=(int)((frame_count-last_frames)*1000/ms);
        samples=min(samples+1,SAMPLES);
        if(windows[APP_MONITOR].open&&!windows[APP_MONITOR].hidden)dirty=true;
    }
    have_baseline=true;last_sample=now;last_idle=idle;last_frames=frame_count;
}
static Color line_colour(void){return th.dark?0x5fa6ff:0x2776ee;}
static void chart(Rect r){
    card(r,16);
    int x=r.x+19,y=r.y+24;
    text(x,y,B14,th.subtle,processors_online()>1?"Ana işlemci etkinliği":"İşlemci etkinliği");
    char pc[22];FMT(pc,"%%%d",cpu[SAMPLES-1]);
    endtext(right(r)-18,y,B20,line_colour(),samples?pc:"…");
    Rect p=box(x,y+27,r.w-38,r.h-95);
    for(int i=0;i<=4;i++)fill(box(p.x,p.y+p.h*i/4,p.w,1),th.line,164);
    for(int i=1;i<6;i++)fill(box(p.x+p.w*i/6,p.y,1,p.h),th.line,104);
    int oldx=0,oldy=0;
    for(int i=SAMPLES-samples;i<SAMPLES;i++){
        int px=p.x+i*(p.w-1)/(SAMPLES-1),py=bottom(p)-cpu[i]*p.h/100;
        if(i>SAMPLES-samples){
            for(int at=oldx;at<px;at++){
                int top=oldy+(py-oldy)*(at-oldx)/(px-oldx);
                fill(box(at,top,1,bottom(p)-top),line_colour(),th.dark?52:33);
            }
            segment(oldx,oldy,px,py,2,line_colour());
        }
        oldx=px;oldy=py;
    }
    if(samples){circle(oldx,oldy,6,line_colour(),51);circle(oldx,oldy,3,line_colour(),255);}
    text(x,bottom(r)-21,M12,th.faint,"Son 45 saniye");
    endtext(right(r)-19,bottom(r)-21,M12,th.subtle,"1 mantıksal çekirdek");
}
static void storage_bar(Rect r,int sym,const char *name,const char *value,int ratio,Color c){
    symbol(sym,r.x,r.y,18,c);
    text(r.x+26,r.y+9,B14,th.ink,name);
    rounded(box(r.x,r.y+31,r.w,8),4,th.field,255);
    if(ratio)rounded(box(r.x,r.y+31,max(6,ratio*r.w/1000),8),4,c,255);
    text(r.x,r.y+58,M13,th.subtle,value);
}
static void tenth(char *s,int cap,u64 bytes){
    u64 v=bytes*10/1048576;
    fmt(s,cap,"%lu,%lu",v/10,v%10);
}
static void overview(Rect r){
    int gap=14,w=r.w,chart_w=w*56/100;
    int h=r.h-116;
    chart(box(r.x,r.y,chart_w,h));
    Rect col=box(r.x+chart_w+gap,r.y,w-chart_w-gap,h);
    card(col,16);
    char n[28],s[64];
    int half=(h-22)/2;
    Rect bar=box(col.x+18,col.y+11+(half-70)/2,col.w-36,70);
    u64 limit=(u64)boot->arena_mib<<20;
    tenth(n,sizeof n,heap_used);
    FMT(s,"%s / %u MiB",n,boot->arena_mib);
    storage_bar(bar,S_CHIP,"Ayrılan bellek",s,limit?(int)(heap_used*1000/limit):0,line_colour());
    fill(box(bar.x,cy(col),bar.w,1),th.line,210);
    char total[28];fs_size(n,sizeof n,fs_used());fs_size(total,sizeof total,fs_capacity());FMT(s,"%s / %s",n,total);
    storage_bar(offset(bar,0,half),S_DISK,volume?"Pruva Diski":"Geçici alan",s,fs_used()*1000/fs_capacity(),th.dark?0x54dbb4:0x0aa685);
    int cw=(w-2*gap)/3;
    const char *titles[]={"Açık pencere","Yeniden çizim","Ağ trafiği"};
    int syms[]={S_PANELS,S_MONITOR,S_NET};
    for(int i=0;i<3;i++){
        Rect b=box(r.x+i*(cw+gap),bottom(r)-102,i==2?w-2*(cw+gap):cw,102);
        card(b,15);
        symbol(syms[i],b.x+15,b.y+15,18,th.subtle);
        text(b.x+40,b.y+24,B13,th.subtle,titles[i]);
        if(!i)FMT(s,"%d",windows_list());
        else if(i==1)FMT(s,"%d / sn",redraws);
        else if(net.connected){
            u64 bytes=net.rx+net.tx;
            if(bytes>0xffffffffull)FMT(s,"%lu GiB",bytes>>30);
            else size_str(s,sizeof s,bytes);
        }else COPY(s,"Çevrimdışı");
        text(b.x+16,b.y+61,i==2?B18:H24,th.ink,s);
        if(!i){symbol(S_RIGHT,right(b)-32,b.y+52,18,th.subtle);hit(b,PAGE,1);}
    }
}
static const char *class_name(Pci *p){
    switch(p->cl){
        case 1:return p->sub==8?"NVMe":p->sub==6?"SATA":p->sub==1?"IDE":"Depolama";
        case 2:return "Ağ kartı";
        case 3:return "Ekran kartı";
        case 4:return p->sub==3?"HD Audio":"Ortam aygıtı";
        case 6:return "Köprü";
        case 12:return p->sub==3?"USB denetleyicisi":"Seri veri yolu";
        default:return "PCI işlevi";
    }
}
static void hardware(Rect r,int i){
    char key[50]={0},s[122]={0};int sym=S_CHIP;
    switch(i){
        case 0:FMT(key,"İşlemci  ·  %d / %d etkin",processors_online(),processors_present());COPY(s,cpu_name);break;
        case 1:COPY(key,"Bellek");FMT(s,"%lu MiB algılandı   ·   %u MiB sistem alanı",boot->memory_bytes>>20,boot->arena_mib);break;
        case 2:COPY(key,"Başlatma");FMT(s,"%s   ·   x86-64   ·   %s",boot->efi?"UEFI":"BIOS",use_irq_timer?"Zamanlayıcı etkin":"Yazılım saati");break;
        case 3:sym=S_MONITOR;COPY(key,"Ekran");FMT(s,"%d × %d   ·   32 bit   ·   %s",sw,sh,boot->efi?"GOP":"VESA");break;
        case 4:sym=S_SOUND;COPY(key,"Ses");COPY(s,sound_name());break;
        case 5:sym=S_KEYBOARD;COPY(key,"Klavye");FMT(s,"%s%s%s",ps2_keyboard?"PS/2":"",usb_keyboard&&ps2_keyboard?"   ·   ":"",usb_keyboard?"USB":ps2_keyboard?"":"Bulunamadı");break;
        case 6:sym=S_MOUSE;COPY(key,"İşaretçi");FMT(s,"%s%s%s",ps2_mouse?"PS/2":"",usb_mouse&&ps2_mouse?"   ·   ":"",usb_mouse?"USB":ps2_mouse?"":"Bulunamadı");break;
        case 7:sym=S_NET;COPY(key,"Ağ");FMT(s,"%s   %s",net.available?net.device:"Desteklenen kart yok",net.connected?net.ip:"");break;
        default:{
            int disk=i-8;
            if(disk<drive_count){
                char cap[32];Drive *d=drives+disk;disk_capacity(cap,sizeof cap,d->sectors);
                FMT(key,"%s %d",d->bus,disk+1);FMT(s,"%s   ·   %s",d->model,cap);sym=S_DISK;
            }else{
                Pci *p=pci+disk-drive_count;
                COPY(key,class_name(p));FMT(s,"PCI %02x:%02x.%x      %04x  /  %04x",p->bus,p->slot,p->func,p->vendor,p->device);
            }
        }
    }
    symbol(sym,r.x+13,cy(r)-9,18,th.subtle);
    text(r.x+45,cy(r),B14,th.ink,key);
    trunc_text(r.x+217,cy(r),r.w-233,M14,th.subtle,s);
}
static void application(Rect r,int i){
    int a=winlist[i];bool hidden=windows[a].hidden;
    const Task *t=user_details(a);
    if(picked==i||is_hot(GO,i))rounded(r,10,picked==i?th.selected:th.hover,255);
    hit(r,GO,i);
    app_icon(apps[a].icon,r.x+8,cy(r)-17,34);
    trunc_text(r.x+53,cy(r),r.w-379,B14,th.ink,apps[a].name);
    char detail[80];
    if(t)FMT(detail,"Kullanıcı   ·   %lu kare",t->frames);
    else COPY(detail,"Sistem");
    text(right(r)-339,cy(r),M13,th.subtle,detail);
    char label[32];FMT(label,"Masa %d",windows[a].space+1);
    endtext(right(r)-70,cy(r),M13,th.subtle,hidden?"Küçültüldü":a==foreground()?"Önde":label);
    if(a!=APP_MONITOR)tool(box(right(r)-44,cy(r)-17,34,34),STOP,a,S_CLOSE,"Pencereyi kapat",false);
}
static void table(Rect r){
    total=page==1?windows_list():8+drive_count+pci_count;
    int h=page==1?50:45;
    rows=max(1,(r.h-16)/h);
    h=min(h+4,(r.h-16)/rows);
    offset_rows=clamp(offset_rows,0,max(0,total-rows));
    picked=clamp(picked,0,max(0,total-1));
    card(r,16);
    for(int i=0;i<rows&&i+offset_rows<total;i++){
        Rect b=box(r.x+8,r.y+8+i*h,r.w-24,h-1);
        if(page==1)application(b,offset_rows+i);
        else {hardware(b,offset_rows+i);if(i+1<rows)fill(box(b.x+46,bottom(b),b.w-63,1),th.line,153);}
    }
    if(total>rows){
        int high=max(21,(r.h-28)*rows/total);
        Rect track=box(right(r)-14,r.y+14,10,r.h-28);
        rounded(box(track.x+3,track.y+(track.h-high)*offset_rows/(total-rows),5,high),3,th.faint,145);
        hit(track,TRACK,high);
    }
}
void monitor_draw(Rect r){
    Rect p=box(r.x+20,r.y+14,r.w-40,39);
    rounded(box(p.x,p.y,376,p.h),12,th.field,255);
    const char *tabs[]={"Genel bakış","Pencereler","Donanım"};
    for(int i=0;i<3;i++)chip(box(p.x+3+124*i,p.y+3,122,33),PAGE,i,tabs[i],page==i);
    char elapsed[50];FMT(elapsed,"%02lu:%02lu:%02lu",now/3600000,(now/60000)%60,(now/1000)%60);
    symbol(S_CLOCK,right(p)-100,cy(p)-9,18,th.subtle);
    endtext(right(p),cy(p),B14,th.subtle,elapsed);
    Rect area=box(p.x,p.y+57,p.w,r.h-95);
    if(!page)overview(area);
    else table(area);
}
static void switch_page(int p){
    page=clamp(p,0,2);picked=offset_rows=0;dirty=true;
}
void monitor_event(Event e,Hit h){
    dirty=true;
    if(e.type==EV_SCROLL){offset_rows+=2*e.scroll;return;}
    if(e.type==EV_RELEASE&&e.button==1){
        if(h.action==PAGE)switch_page(h.index);
        if(h.action==GO&&h.index>=0&&h.index<total)focus_window(winlist[h.index]);
        if(h.action==STOP&&h.index!=APP_MONITOR)close_app(h.index);
        if(h.action==TRACK)offset_rows=(e.y-h.r.y-h.index/2)*(total-rows)/max(1,h.r.h-h.index);
    }
    if(e.type!=EV_KEY)return;
    if(e.key>=KEY_1&&e.key<=KEY_3){switch_page(e.key-KEY_1);return;}
    if(e.key==KEY_TAB){switch_page((page+1)%3);return;}
    if(!page)return;
    int move=e.key==KEY_UP?-1:e.key==KEY_DOWN?1:e.key==KEY_PGUP?-rows:e.key==KEY_PGDN?rows:0;
    if(e.key==KEY_HOME)move=-total;
    if(e.key==KEY_END)move=total;
    if(page==2){offset_rows+=move;return;}
    if(move){
        picked=clamp(picked+move,0,max(0,total-1));
        offset_rows=clamp(offset_rows,picked-rows+1,picked);
    }
    if(picked<total&&e.key==KEY_ENTER)focus_window(winlist[picked]);
    if(picked<total&&e.key==KEY_DELETE&&winlist[picked]!=APP_MONITOR)close_app(winlist[picked]);
}
