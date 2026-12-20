#include <stdlib.h>
/* Exercise the same renderer, widget code and files under sanitizers. Only
 * platform I/O is substituted. VM tests separately cover the actual devices. */
#include "apps.h"
#include "picker.h"
#include "../apps/pusula.h"
#include "../apps/write.h"
#include "sound.h"
#include "removable.h"
Drive removable[USB_DISKS]; int removable_count;Pci pci[192];int pci_count;
u64 cpu_idle_ms(void){return 0;}
u32 usb_media_epoch;
void removable_probe(void){}
bool hardware_entropy(void *dst,int n){(void)dst;(void)n;return false;}
#include "task.h"
bool use_irq_timer=false;
void enter_user(Registers *r,u64 map){(void)r;(void)map;abort();}
u64 *kernel_map(void){abort();}
bool user_nx(void){return false;}
void interrupt_entry(u64 *r){(void)r;abort();}
#include "http.h"
#include "network.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
BootInfo host;
BootInfo *boot=&host;
static Payload header;
const Payload *payload=&header;
char cpu_name[64]="Test x86-64";
u32 tsc_mhz=2400;
u64 heap_used;
bool ps2_keyboard=true,ps2_mouse=true,usb_keyboard,usb_mouse;
Network net;
void network_refresh(void){}
static u64 clock_ms=1500;
void *alloc(size_t n,size_t a){
    void *p;assert(!posix_memalign(&p,max(8,a),n));memset(p,0,n);heap_used+=n;return p;
}
void logf_(const char *s,...){(void)s;}
void panic(const char *s){fprintf(stderr,"panic: %s\n",s);abort();}
Date get_date(int tz){(void)tz;return (Date){2026,12,18,18,54,4};}
u64 millis(void){return clock_ms;}
u32 random32(void){return rand();}
void poweroff(void){abort();}
void reboot(void){abort();}
void sound_play(int hz,int ms){(void)hz;(void)ms;}
void sound_quiet(void){}
bool sound_pcm_ready(void){return true;}
const char *sound_input_name(void){return "HD Audio · Hat girişi";}
bool sound_record_begin(void){return false;}
int sound_record_read(i16 *p){(void)p;return 0;}
bool sound_record_end(void){return true;}
bool sound_stream(PcmSource s){(void)s;return true;}
bool sound_video(PcmSource s){(void)s;return true;}
u32 sound_queued(void){return 0;}
const char *sound_name(void){return "Sanal ses kartı";}
bool web_connected(void){return false;}
Http *http_begin(const Address *a,u32 limit){(void)a;(void)limit;return NULL;}
const Response *http_poll(Http *h){(void)h;return NULL;}
bool http_pause(Http *h,bool paused){(void)h;(void)paused;return false;}
bool http_accept(Http *h,HttpConsume consume){(void)h;(void)consume;return false;}
void *http_take_file(Http *h){(void)h;return NULL;}
void http_cancel(Http **owner){*owner=NULL;}
static void check_filter(void){
    for(int iter=0;iter<23;iter++){
        int w=1+rand()%605,h=1+rand()%330;
        if(!iter){w=1;h=1;}
        u32 *buf=malloc(w*h*4);
        for(int i=0;i<w*h;i++)buf[i]=random32();
        Rect r=box(rand()%161-120,rand()%165-100,1+rand()%(sw+30),1+rand()%sh);
        clip=box(rand()%128,rand()%127,sw-255,sh-198);
        if(!iter){r=SCREEN;clip=SCREEN;}
        blit_image(r,buf,w,h,0);
        Rect q=intersect(r,clip);
        int t=min((w<<16)/r.w,(h<<16)/r.h);
        for(int y=q.y;y<bottom(q);y++){
            int v=((h<<16)-r.h*t)/2+(y-r.y)*t;
            int b=v>>16,d=min(b+1,h-1);
            for(int x=q.x;x<right(q);x++){
                int u=((w<<16)-r.w*t)/2+(x-r.x)*t;
                int a=u>>16,c=min(a+1,w-1),p=(u>>8)&255;
                u32 col=mix(mix(buf[b*w+a],buf[b*w+c],p),
                            mix(buf[d*w+a],buf[d*w+c],p),(v>>8)&255);
                assert(col==pixels[y*sw+x]);
            }
        }
        free(buf);
    }
    clip=SCREEN;
}
static int screenshots;
static void render(int id){
    clock_ms+=240;
    ui_tick();ui_frame();present_cursor(true,true);
    if(id>=0&&screenshots){
        char path[128];snprintf(path,sizeof(path),".work/layout/%dx%d-%02d.ppm",sw,sh,id);
        FILE *out=fopen(path,"wb");assert(out);
        fprintf(out,"P6\n%d %d\n255\n",sw,sh);
        for(int i=0;i<sw*sh;i++){
            u32 p=pixels[i];
            u8 data[3]={p>>16,p>>8,p};fwrite(data,1,3,out);
        }
        assert(!fclose(out));
    }
}
static void test_key(int k,int mods){
    ui_event((Event){.type=EV_KEY,.key=k,.mods=mods,.ch=key_char(k,mods,false,layout_us)});
}
static void exercise_history(void){
    test_key(KEY_V,MOD_META);assert(popup==POP_CLIPBOARD);render(72);
    test_key(KEY_ENTER,0);test_key(KEY_ESC,0);
    for(int i=0;i<38;i++){
        FMT(clipboard,"Not %d",i);clipboard_record();
        if(i==0){
            test_key(KEY_V,MOD_META);test_key(KEY_SPACE,0);test_key(KEY_ESC,0);
        }
    }
    test_key(KEY_V,MOD_META);render(73);test_key(KEY_PGDN,0);render(74);
    test_key(KEY_TAB,0);test_key(KEY_ENTER,0);assert(!strcmp(clipboard,"Not 0"));
    test_key(KEY_V,MOD_META);test_key(KEY_DELETE,MOD_CTRL|MOD_SHIFT);
    assert(!*clipboard);render(75);
    test_key(KEY_F6,0);test_key(KEY_ESC,0);assert(!popup);
}
static void exercise_timeout(void){
    /* No I/O on this mock. Also cover the idle path with a modal and
     * an unsent replacement password on screen. */
    Drive empty={.model="Layout",.sectors=DISK_MIN,.profiles=1};
    volume=&empty;fs_encrypted=true;prefs.auto_lock=1;fs_dirty=false;
    security_open();assert(ui_mode==MODE_SECURITY);render(61);
    test_key(KEY_ENTER,0);render(62);
    test_key(KEY_A,0);
    clock_ms+=59000;ui_tick();assert(ui_mode==MODE_SECURITY);
    test_key(KEY_B,0);clock_ms+=59000;ui_tick();assert(ui_mode==MODE_SECURITY);
    clock_ms+=1100;ui_tick();assert(ui_mode==MODE_LOCKED);render(63);
    fs_encrypted=false;volume=NULL;test_key(KEY_ENTER,0);
    assert(ui_mode==MODE_DESKTOP);
    volume=&empty;fs_encrypted=true;fs_dirty=false;
    modal_open=true;
    clock_ms+=60200;ui_tick();
    assert(ui_mode==MODE_LOCKED&&modal_open);
    modal_open=false;volume=NULL;fs_encrypted=false;
    test_key(KEY_ENTER,0);assert(ui_mode==MODE_DESKTOP);
    prefs.auto_lock=0;
}
int main(int argc,char **argv){
    assert(argc>=4);
    screenshots=argc>=5;
    int width=atoi(argv[1]),height=atoi(argv[2]);
    host=(BootInfo){.width=width,.height=height,.pitch=width+9,.arena_mib=96,.memory_bytes=512<<20};
    host.framebuffer=(u64)alloc((width+9)*height*4,16);
    FILE *pack=fopen(argv[3],"rb");assert(pack);
    fseek(pack,0,SEEK_END);int size=ftell(pack);rewind(pack);
    u8 *data=malloc(size);assert(fread(data,1,size,pack)==(size_t)size);fclose(pack);
    gfx_init(data,size);check_filter();fs_init();ui_init();
    render(20);test_key(KEY_F2,0);render(21);test_key(KEY_ESC,0);
    test_key(KEY_ENTER,0);render(22);
    assert(ui_mode==MODE_DESKTOP);
    exercise_history();exercise_timeout();
    for(int i=0;i<APP_SETUP;i++){
        launch(i,-1);render(i);
        assert(foreground()==i);
        Rect r=windows[i].frame;
        assert(r.x>=0&&r.y>=TOPBAR&&right(r)<=sw&&bottom(r)<=sh);
        if(i==APP_WEB){
            assert(tab&&parse_url(&tab->reply.addr,"https://pruva.test/"));
            tab->reply.phase=HTTP_READY;tab->reply.html=true;
            tab->reply.body="<title>Türkçe belge</title><h1>İstanbul</h1><p>Gün doğdu.</p>"
                "<img src='/some.png' alt='İstanbul sabahı'><img src='/two.jpg' alt='Deniz'>"
                "<h2>Başlık</h2><p>Sayfanın sonu.</p>";
            tab->page=page_acquire(sizeof *tab->page);assert(tab->page);
            read_article(tab->page,&tab->reply);
            assert(tab->page->images==2);
            tab->focus=false;render(68);
            test_key(KEY_I,MOD_CTRL);assert(tab->pictures);
            Color *sample=alloc(630*318*4,16);
            tab->inline_image[1]=(RasterImage){sample,630,318};
            tab->inline_image[2]=(RasterImage){sample,1,1};
            render(69);
            test_key(KEY_PGDN,0);render(70);
            test_key(KEY_I,MOD_CTRL);render(71);assert(!tab->pictures);
            tab->inline_image[1]=tab->inline_image[2]=(RasterImage){0};free(sample);
            tab->reply.body="<form action='/ara'><input name=q type=search value='İzmir'>"
                "<select name=yer><option>Deniz</select><button>Göster</button></form>";
            read_article(tab->page,&tab->reply);tab->reflow=tab->scroll=0;
            render(86);test_key(KEY_TAB,0);assert(tab->control==2);
            test_key(KEY_ENTER,0);render(87);assert(*tab->draft);
            test_key(KEY_ESC,0);render(88);assert(!*tab->draft);
            tab->reply.streamed=true;tab->reply.download=true;
            tab->reply.phase=HTTP_OFFER;tab->reply.length=512*1024*1024;
            COPY(tab->filename,"Yolculuk-defteri-uzun-bir-belge-ismi.bin");render(89);
            tab->reply.phase=HTTP_WAITING;tab->reply.received=265719593;tab->rate=4928513;render(90);
            tab->reply.paused=true;render(91);
            tab->reply.phase=HTTP_READY;tab->reply.paused=false;render(92);
        }
        if(i==APP_WRITER){
            assert(draft()&&rich_valid(article()));
            test_key(KEY_1,MOD_CTRL);test_key(KEY_G,0);test_key(KEY_A,0);
            test_key(KEY_ENTER,0);test_key(KEY_B,MOD_CTRL);
            test_key(KEY_T,0);test_key(KEY_A,0);test_key(KEY_B,0);
            assert(article()->length==6&&article()->para[0]==P_TITLE&&article()->run[4]==R_BOLD);
            render(75);
            test_key(KEY_A,MOD_CTRL);test_key(KEY_I,MOD_CTRL);
            test_key(KEY_Z,MOD_CTRL);test_key(KEY_Y,MOD_CTRL);
            assert(article()->run[4]==(R_BOLD|R_ITALIC));
            test_key(KEY_H,MOD_CTRL);test_key(KEY_G,0);test_key(KEY_TAB,0);
            test_key(KEY_N,0);test_key(KEY_ENTER,0);render(76);test_key(KEY_ESC,0);
            assert(article()->text[0]=='n'&&rich_valid(article()));
            test_key(KEY_END,MOD_CTRL);test_key(KEY_ENTER,MOD_CTRL);test_key(KEY_M,0);
            render(77);
            for(int j=W_STYLE;j<=W_TONE;j++){
                app_input(i,(Event){.type=EV_RELEASE,.button=1},(Hit){.owner=i,.action=j});
                render(78+j-W_STYLE);
                test_key(KEY_ESC,0);
            }
            test_key(KEY_A,MOD_CTRL);test_key(KEY_X,MOD_CTRL);test_key(KEY_V,MOD_CTRL);
            assert(rich_valid(article()));
            test_key(KEY_S,MOD_CTRL|MOD_SHIFT);assert(picker_active());test_key(KEY_ESC,0);
        }
        if(i==APP_NOTES){
            test_key(KEY_O,MOD_CTRL);assert(picker_active()&&modal_open);render(64);
            test_key(KEY_L,MOD_CTRL);test_key(KEY_A,0);test_key(KEY_ENTER,0);render(65);
            test_key(KEY_ESC,0);test_key(KEY_ESC,0);assert(!picker_active()&&!modal_open);
            test_key(KEY_S,MOD_CTRL|MOD_SHIFT);assert(picker_active()&&modal_open);render(66);
            test_key(KEY_N,MOD_CTRL|MOD_SHIFT);render(67);
            test_key(KEY_ESC,0);test_key(KEY_ESC,0);assert(!picker_active()&&!modal_open);
        }
        if(i==APP_SETTINGS)for(int j=1;j<=PREF_DISPLAY;j++){settings_show(j);render(30+j);}
        windows[i].frame=box(-15,55,apps[i].minw,apps[i].minh);
        render(-1);
        windows[i].frame=box(width-170,height-135,r.w,r.h);
        render(-1);
        windows[i].frame=r;
        maximize(i);render(-1);close_app(i);
    }
    for(int i=POP_LAUNCH;i<=POP_CONTEXT;i++){set_popup(i);render(22+i);}
    set_popup(0);
    switch_look();render(27);
    for(int i=0;i<APP_SETUP;i++){launch(i,-1);render(-1);}
    render(28);toggle_desktop();render(29);
    printf("Desktop, windows, clip, off-screen drawing, popups %dx%d: PASS (%lu bytes allocated)\n",sw,sh,heap_used);
    return 0;
}
