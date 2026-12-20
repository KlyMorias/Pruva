/* Perde: stream the selected file. No user process receives a file handle.
 * Indexing, reading packets and decoding can each yield to the desktop. */
#include "apps.h"
#include "picker.h"
#include "frames.h"
#include "sound.h"
#include "bitmap.h"
enum { LIBRARY,INDEXING,SCREENING,FAILED };
enum { CHOOSE=1,BACK,IMPORT,PLAY,SKIP,SEEK,MUTE,AUDIO,FIT,CAPTURE,FULL,VIEW };
static Avi movie;
static Frames frames;
static int mode,top,rows,choice;
static struct {
    int id;
    u32 revision,position,target,shown,start_ms;
    u64 audio,stamp,refresh,audio_end,until;
    bool playing,linked,audio_error,muted,system_muted,fill,autoplay,cinema,controls;
    const char *error;
} v;
static int level=78;
static int entries[FS_MAX];
static bool film(int i){
    if(i==0)return true;
    Node *n=node(i);
    return n&&n->type==NODE_VIDEO&&!fs_child(FS_TRASH,i);
}
static bool accessible(void){return !v.id||(film(v.id)&&file_revision[v.id]==v.revision);}
static int titles(void){
    int count=1;entries[0]=0;
    for(int i=FS_FIRST;i<FS_MAX;i++)if(film(i))entries[count++]=i;
    choice=clamp(choice,0,max(0,count-1));return count;
}
static bool fetch(void *unused,u32 pos,void *out,u32 bytes){
    (void)unused;
    if(!v.id){
        size_t n;const u8 *data=demo_clip(&n);
        if(pos>n||bytes>n-pos)return false;
        memcpy(out,data+pos,bytes);return true;
    }
    return accessible()&&fs_read_at(v.id,pos,out,bytes);
}
static bool samples(i16 *stereo,int n){
    u8 bytes[4096*4];
    u32 first=v.audio/PCM_OUT;
    Wave part;
    if(!v.playing||first>=movie.audio.frames){
        memset(stereo,0,n*4);return false;
    }
    if(n>1024||!avi_audio(&movie,first,(n*movie.audio.hz+PCM_OUT-1)/PCM_OUT+1,bytes,&part)){
        v.audio_error=true;memset(stereo,0,n*4);return false;
    }
    u64 offset=(u64)first*PCM_OUT,phase=v.audio-offset;
    int done=wave_render(bytes,&part,&phase,level,stereo,n);
    v.audio=offset+phase;
    if(done==n&&v.audio<(u64)movie.audio.frames*PCM_OUT)return true;
    v.audio_end=millis()+110;
    return false;
}
static void disconnect(void){
    if(v.linked){sound_video(NULL);v.linked=false;}
}
static void sync_audio(void){
    v.system_muted=prefs.muted;
    disconnect();v.audio_end=0;v.stamp=millis();v.start_ms=v.position;
    if(!v.playing||v.muted||prefs.muted||!sound_pcm_ready()||!movie.audio.frames||v.audio_error)return;
    v.audio=(u64)v.position*movie.audio.hz*PCM_OUT/1000;
    if(v.audio>=(u64)movie.audio.frames*PCM_OUT)return;
    v.linked=sound_video(samples);
}
void video_pause(void){
    if(!v.playing)return;
    v.playing=false;disconnect();dirty=true;
    logf_("Movie: paused ms=%u\n",v.position);
}
void video_close(void){
    video_pause();disconnect();frames_close(&frames);avi_close(&movie);
    memset(&v,0,sizeof v);mode=LIBRARY;
}
static void failed(int error){
    video_close();mode=FAILED;
    switch(error){
        case AVI_IO:v.error="Dosya değişti veya bir bölümü okunamadı.";break;
        case AVI_MEMORY:v.error="Bu çözünürlük için yeterli bellek yok. Diğer uygulamaları kapat.";break;
        case AVI_CODEC:v.error="AVI içinde MJPEG veya sıkıştırılmamış 24 ya da 32 bit video gerekli.";break;
        case AVI_LIMIT:v.error="En çok 2,07 megapiksel ve 131.072 kare desteklenir.";break;
        default:v.error="AVI başlığı, görüntü veya ses verisi geçersiz.";break;
    }
    logf_("Movie: stopped code=%d\n",error);dirty=true;
}
static void open_movie(int id){
    video_close();dirty=true;
    if(!film(id))return;
    v.id=id;v.revision=file_revision[id];v.shown=~0u;
    size_t n;
    if(id)n=node(id)->len;
    else demo_clip(&n);
    int code=avi_open(&movie,n,fetch,NULL);
    if(code<0){failed(code);return;}
    logf_("Movie: opening id=%d size=%ux%u rate=%u/%u\n",id,movie.width,movie.height,movie.fps_num,movie.fps_den);
    mode=INDEXING;
}
void video_begin(int arg){
    choice=0;top=rows=1;open_movie(arg);
    if(arg>0){
        int n=titles();for(int i=1;i<n;i++)if(entries[i]==arg)choice=i;
        top=max(1,choice);
    }
}
static u32 frame_at(u32 ms){
    return min(movie.frames-1,(u64)ms*movie.fps_num/((u64)movie.fps_den*1000));
}
static u32 time_at(u32 index){
    return ((u64)index*1000*movie.fps_den+movie.fps_num-1)/movie.fps_num;
}
static void seek(int ms){
    v.position=clamp(ms,0,movie.milliseconds);
    v.target=frame_at(v.position);
    if(v.position==movie.milliseconds)v.playing=false;
    sync_audio();dirty=true;
    logf_("Movie: seek target=%u ms=%u\n",v.target,v.position);
}
static void step_frame(int direction){
    video_pause();
    int index=clamp((int)v.target+direction,0,movie.frames-1);
    seek(time_at(index));
}
static void play(void){
    if(v.playing){video_pause();return;}
    if(v.position==movie.milliseconds)seek(0);
    v.playing=true;sync_audio();dirty=true;
    logf_("Movie: play ms=%u PCM=%d\n",v.position,v.linked);
}
bool video_cinema(void){
    return v.cinema&&mode==SCREENING&&foreground()==APP_VIDEO&&!popup&&!modal_open;
}
bool video_cursor(void){return !video_cinema()||!v.playing||v.controls;}
void video_wake(void){
    if(!v.controls)dirty=true;
    v.until=now+2200;v.controls=true;
}
bool video_toggle(void){
    if(mode!=SCREENING)return false;
    v.cinema=!v.cinema;video_wake();dirty=true;
    logf_("Movie: full=%d\n",v.cinema);
    return true;
}
bool video_keys(int direction){
    if(mode!=SCREENING||(!v.playing&&foreground()!=APP_VIDEO))return false;
    if(direction)seek((int)v.position+direction*5000);
    else play();
    video_wake();return true;
}
static void run_clock(void){
    if(!v.playing)return;
    if(v.audio_error){
        v.audio_error=false;v.muted=true;sync_audio();
        toast(S_WARNING,"Ses okunamadı. Görüntü devam ediyor.");
    }
    if(v.system_muted!=prefs.muted){
        sync_audio();
        logf_("Movie: system mute=%d PCM=%d\n",v.system_muted,v.linked);
    }
    u64 at=millis();
    if(v.linked){
        u64 scale=(u64)movie.audio.hz*PCM_OUT;
        u32 written=v.audio*1000/scale;
        u32 queue=sound_queued()*1000/PCM_OUT;
        if(v.audio_end)queue=min(queue,v.audio_end>at?v.audio_end-at:0);
        if(written>queue)v.position=max(v.position,written-queue);
        if(v.audio>=(u64)movie.audio.frames*PCM_OUT&&!queue){
            v.linked=false;v.stamp=at;v.start_ms=v.position;
        }
    }else v.position=v.start_ms+min(movie.milliseconds,at-v.stamp);
    if(v.position>=movie.milliseconds){
        v.position=movie.milliseconds;video_pause();
        logf_("Movie: ended frames=%u decoded=%lu\n",movie.frames,frames.task.frames);
    }
    v.target=frame_at(v.position);
}
void video_tick(void){
    if(mode==LIBRARY||mode==FAILED)return;
    if(!accessible()){failed(AVI_IO);return;}
    if(v.cinema&&!video_cinema()){v.cinema=false;dirty=true;}
    if(v.cinema&&v.playing&&v.controls&&now>=v.until&&!pointer_buttons){
        v.controls=false;dirty=true;
    }
    if(windows[APP_VIDEO].hidden||windows[APP_VIDEO].space!=active_space){video_pause();return;}
    if(mode==INDEXING){
        int code=avi_index(&movie,16);
        if(code<0){failed(code);return;}
        if(!code){
            if(now>=v.refresh){dirty=true;v.refresh=now+96;}
            return;
        }
        if(!frames_open(&frames,&movie)){failed(AVI_MEMORY);return;}
        logf_("Movie: indexed frames=%u samples=%u duration=%u\n",movie.frames,movie.audio.frames,movie.milliseconds);
        mode=SCREENING;v.refresh=0;dirty=true;
    }
    run_clock();
    if(!frames.active&&v.shown!=v.target&&!frames_begin(&frames,v.target)){failed(AVI_BAD);return;}
    if(frames.active){
        int code=frames_step(&frames);
        if(code<0){failed(code);return;}
        if(code==AVI_READY){
            if(v.shown>=movie.frames||!v.playing)dirty=true;
            else animation_request(APP_VIDEO);
            v.shown=frames.index;v.refresh=now+200;
            if(!v.playing)logf_("Movie: displayed frame=%u\n",v.shown);
            if(v.autoplay){v.autoplay=false;play();}
        }
    }
    if(v.playing&&now>=v.refresh){animation_request(APP_VIDEO);v.refresh=now+200;}
}
static void capture_frame(void){
    const u32 *src=frames_pixels(&frames);
    if(!src||!accessible())return;
    video_pause();
    Bitmap h=bitmap_header(movie.width,movie.height);
    u8 *raw=fs_staging(h.size);
    if(!raw){toast(S_WARNING,"Kare için yeterli alan yok.");return;}
    memcpy(raw,&h,sizeof h);
    int stride=align_up(h.w*3,4);
    for(int y=0;y<h.h;y++){
        u8 *row=raw+h.offset+(h.h-y-1)*stride;
        for(int x=0;x<h.w;x++){
            u32 c=src[y*h.w+x];
            *row++=c;*row++=c>>8;*row++=c>>16;
        }
        memset(row,0,stride-h.w*3);
    }
    int id=fs_unique(FS_PICTURES,NODE_PICTURE,"Film karesi",".bmp");
    if(id<0||!fs_publish_staged(id,h.size)){
        if(id>=0){fs_trash(id);fs_remove(id);}
        toast(S_WARNING,"Kare kaydedilemedi.");return;
    }
    toast(S_IMAGE,"Video karesi Resimler’e kaydedildi.");
    logf_("Movie: captured frame=%u id=%d\n",v.shown,id);
}

/* The first item is immutable artwork from the boot pack. User films are
 * always real PruvaFS entries and need no second library database. */
static void premiere(Rect r,bool on){
    shadow(r,19,9,48);
    gradient(r,19,0x193a51,0x081629);
    int wide=min(r.w-185,r.h*2+42),x=right(r)-wide;
    Rect art=box(x,r.y,wide,r.h);
    picture(art,19,W_UFUK);
    Rect q=intersect(clip,art);
    for(int y=q.y;y<bottom(q);y++){
        Color c=mix(0x193a51,0x081629,(y-r.y)*255/r.h);
        for(int dx=max(0,q.x-x);dx<min(right(q)-x,wide*2/5);dx++){
            int f=clamp((dx-18)*256/(wide*2/5-18),0,256);
            f=f*f*(768-2*f)/65536;
            u32 *p=pixels+y*sw+x+dx;*p=mix(c,*p,f);
        }
    }
    border(r,19,on?0x85d5ff:WHITE,on?255:80);
    if(on)border(inset(r,1),18,0x98ddff,132);
    int tx=r.x+26,cy1=cy(r);
    text(tx,cy1-r.h/3+2,B11,0xb4ddf9,"PRUVA FİLM     /     00:18");
    text(tx-1,cy1-7,H32,WHITE,"Ufuk");
    Rect start=box(tx,cy1+r.h/3-20,111,34);
    rounded(start,17,WHITE,is_hot(CHOOSE,0)?255:224);
    label_icon(start,S_PLAY,B14,0x0e2c42,"Oynat");
    hit(r,CHOOSE,0);
}
static void library(Rect r){
    int n=titles(),x=r.x+24,y=r.y,w=r.w-48;
    int hero=clamp(r.h*40/100,132,231);
    int offset=78+hero+22;
    rows=max(1,(r.h-offset-36)/58);
    if(n>1&&r.h-offset<88){
        hero=max(119,r.h-78-22-91);offset=78+hero+16;
    }
    top=clamp(top,1,max(1,n-rows));
    text(x,y+35,B22,th.ink,"Video arşivi");
    text(x,y+58,M13,th.subtle,"AVI   ·   MJPEG veya RGB   ·   PCM ses");
    btn(box(right(r)-164,y+23,140,40),IMPORT,0,"İçe aktar",S_DOWNLOAD,false,false);
    if(n==1)hero=min(r.h-135,336);
    premiere(box(x,y+78,w,hero),choice==0);
    for(int i=top;i<min(top+rows,n);i++){
        int id=entries[i];Node *f=node(id);bool on=i==choice;
        Rect row=box(x,y+offset+(i-top)*58,w-(n-1>rows?13:0),52);
        if(on||is_hot(CHOOSE,id))rounded(row,14,on?th.selected:th.hover,255);
        else card(row,14);
        if(on)border(row,14,th.accent,147);
        char cap[35];fs_size(cap,sizeof cap,f->len);
        symbol(S_MOVIE,x+16,cy(row)-12,24,th.subtle);
        trunc_text(x+58,cy(row)-10,row.w-202,B15,th.ink,f->name);
        trunc_text(x+58,cy(row)+11,row.w-202,M13,th.subtle,node(f->parent)->name);
        endtext(right(row)-62,cy(row),M13,th.subtle,cap);
        symbol(S_PLAY,right(row)-37,cy(row)-10,20,th.ink);
        hit(row,CHOOSE,id);
    }
    if(n-1>rows){
        int room=rows*58-6,thumb=max(18,room*rows/(n-1));
        rounded(box(x+w-4,y+offset+(top-1)*(room-thumb)/(n-rows-1),4,thumb),2,th.faint,180);
    }
    text(x,bottom(r)-21,M13,th.subtle,"Enter   Aç      ·      Boşluk   Oynat      ·      Ctrl + S   Kare al      ·      F11   Tam ekran");
}
static void timestamp(char *s,int cap,u32 ms){
    unsigned sec=ms/1000;
    if(sec>=3600)fmt(s,cap,"%u:%02u:%02u",sec/3600,(sec/60)%60,sec%60);
    else fmt(s,cap,"%02u:%02u",sec/60,sec%60);
}
static void timeline(Rect r){
    int x=r.x+30,w=r.w-60,y=bottom(r)-76;
    char here[24],end[24],info[72];
    timestamp(here,sizeof here,v.position);timestamp(end,sizeof end,movie.milliseconds);
    text(x,y,M13,th.subtle,here);endtext(x+w,y,M13,th.subtle,end);
    Rect line=box(x+76,y-3,w-152,6);
    rounded(line,3,th.line,255);
    int used=(u64)line.w*v.position/movie.milliseconds;
    if(used)rounded(box(line.x,line.y,used,6),3,th.accent,255);
    circle(line.x+used,y,is_hot(SEEK,0)?8:6,th.accent,255);
    hit(box(line.x,y-14,line.w,28),SEEK,0);
    y+=40;
    tool(box(cx(r)-75,y-17,34,34),SKIP,-5000,S_PREV,"5 saniye geri   ·   ←",false);
    btn(box(cx(r)-25,y-19,50,38),PLAY,0,"",v.playing?S_PAUSE:S_PLAY,true,false);
    tool(box(cx(r)+41,y-17,34,34),SKIP,5000,S_NEXT,"5 saniye ileri   ·   →",false);
    if(movie.audio.frames){
        tool(box(x-9,y-17,34,34),MUTE,0,(v.muted||prefs.muted||!level)?S_MUTE:S_SOUND,"Sesi aç veya kapat   ·   M",false);
        int dx=x+33,width=min(125,w/2-134);
        rounded(box(dx,y-3,width,6),3,th.line,255);
        rounded(box(dx,y-3,width*level/100,6),3,th.accent,255);
        circle(dx+width*level/100,y,6,th.accent,255);
        hit(box(dx,y-14,width,28),AUDIO,0);
    }else text(x,y,M13,th.subtle,movie.audio_skipped?"PCM ses gerekli":"Sessiz video");
    FMT(info,"%u / %u",v.shown<movie.frames?v.shown+1:0,movie.frames);
    endtext(x+w-75,y,M13,th.subtle,info);
    tool(box(x+w-67,y-17,32,34),SKIP,-1,S_LEFT,"Önceki kare   ·   Ctrl + ←",false);
    tool(box(x+w-31,y-17,32,34),SKIP,1,S_RIGHT,"Sonraki kare   ·   Ctrl + →",false);
}
static void image_frame(Rect display,bool full){
    rounded(display,full?0:14,0x03070c,255);
    const u32 *image=frames_pixels(&frames);
    if(image){
        Rect frame=display;
        if(!v.fill){
            int ww=movie.width,hh=movie.height;
            if(display.w*hh>display.h*ww)frame.w=max(1,ww*display.h/hh);
            else frame.h=max(1,hh*display.w/ww);
            frame.x=cx(display)-frame.w/2;frame.y=cy(display)-frame.h/2;
        }
        blit_image(frame,image,movie.width,movie.height,full?0:10);
        hit(display,VIEW,0);
    }else center(cx(display),cy(display),M15,0xe2ebfa,"Görüntü hazırlanıyor…");
}

void video_projection(void){
    owner=APP_VIDEO;clip=SCREEN;
    image_frame(SCREEN,true);
    if(!v.controls&&v.playing)return;
    Theme save=th;
    th.dark=true;th.ink=WHITE;th.subtle=0xd8e9fa;th.line=0x53657d;
    th.card=0x2c3c50;th.hover=0x3d4f68;th.accent=0x176a9d;
    int w=min(sw-48,848);
    Rect panel=box((sw-w)/2,sh-132,w,105);
    shadow(panel,30,15,90);frosted(panel,30,0x061021,179);
    border(panel,30,WHITE,65);timeline(panel);
    Rect badge=box(24,22,min(sw-144,tw(B15,v.id?node(v.id)->name:"Ufuk")+132),45);
    frosted(badge,22,0x061021,167);border(badge,22,WHITE,58);
    symbol(S_MOVIE,badge.x+15,badge.y+11,23,WHITE);
    trunc_text(badge.x+50,cy(badge),badge.w-129,B15,WHITE,v.id?node(v.id)->name:"Ufuk");
    symbol(v.muted||prefs.muted||!level||!movie.audio.frames?S_MUTE:S_SOUND,right(badge)-43,badge.y+12,21,WHITE);
    Rect back=box(sw-146,22,122,45);
    frosted(back,22,0x061021,is_hot(FULL,0)?212:167);border(back,22,WHITE,58);
    label_icon(back,S_RESTORE,B14,WHITE,"Çık   Esc");hit(back,FULL,0);
    th=save;
}
void video_draw(Rect r){
    if(mode==LIBRARY){library(r);return;}
    int x=r.x+22,y=r.y+27,w=r.w-44;
    tool(box(x-4,y-18,36,36),BACK,0,S_LEFT,"Video arşivi   ·   Esc",false);
    if(mode==FAILED){
        text(x+44,y,B17,th.ink,"Perde");
        symbol(S_WARNING,cx(r)-24,cy(r)-84,48,th.bad);
        center(cx(r),cy(r),B19,th.ink,"Video açılamadı");
        center(cx(r),cy(r)+38,M14,th.subtle,v.error);
        btn(box(cx(r)-80,cy(r)+74,160,40),BACK,0,"Arşive dön",S_LEFT,false,false);
        return;
    }
    trunc_text(x+45,y,w-415,B15,th.ink,!v.id?"Ufuk":film(v.id)?node(v.id)->name:"Perde");
    char detail[75];
    if(mode==INDEXING){
        FMT(detail,"Video taranıyor   ·   %%%u",movie.percent);
        center(cx(r),cy(r)-19,B18,th.ink,detail);
        rounded(box(cx(r)-125,cy(r)+21,250,7),4,th.line,255);
        rounded(box(cx(r)-125,cy(r)+21,max(6,movie.percent*250/100),7),4,th.accent,255);
        return;
    }
    FMT(detail,"%u × %u   ·   %u fps   ·   %s",movie.width,movie.height,
        (movie.fps_num+movie.fps_den/2)/movie.fps_den,movie.codec==AVI_MJPEG?"MJPEG":"RGB");
    endtext(right(r)-169,y,M13,th.subtle,detail);
    tool(box(right(r)-148,y-17,36,34),CAPTURE,0,S_CAPTURE,"Kareyi kaydet   ·   Ctrl + S",false);
    tool(box(right(r)-58,y-17,36,34),FULL,0,S_MAXIMIZE,"Tam ekran   ·   F11",false);
    tool(box(right(r)-103,y-17,36,34),FIT,0,S_ARROWS,"Sığdır veya doldur   ·   F",v.fill);
    Rect display=box(r.x+12,r.y+54,r.w-24,r.h-153);
    image_frame(display,false);
    timeline(r);
}
static void sound_level(int value){
    level=clamp(value,0,100);
    if(v.muted&&level){v.muted=false;sync_audio();}
    dirty=true;
}
static void mute(void){
    if(prefs.muted){master_mute();v.muted=false;}
    else if(!level){level=78;v.muted=false;}
    else v.muted=!v.muted;
    sync_audio();dirty=true;
    logf_("Movie: muted=%d\n",v.muted);
}
void video_event(Event e,Hit h){
    if(e.type==EV_KEY){
        int k=e.key;
        if(k==KEY_ESC){
            if(v.cinema)video_toggle();
            else{video_close();dirty=true;}
            return;
        }
        if(k==KEY_E&&(e.mods&MOD_CTRL)&&v.id>=FS_FIRST&&accessible()){
            if(v.cinema)video_toggle();
            video_pause();launch(APP_TRANSFER,v.id);return;
        }
        if(k==KEY_O&&(e.mods&MOD_CTRL)){
            video_pause();
            if(e.mods&MOD_SHIFT)launch(APP_TRANSFER,-1);
            else picker_open(APP_VIDEO,NODE_VIDEO,v.id>=FS_FIRST&&film(v.id)?node(v.id)->parent:FS_DOCS);
            return;
        }
        if(mode==LIBRARY){
            int n=titles();
            if(k==KEY_UP||k==KEY_DOWN)choice+=k==KEY_UP?-1:1;
            if(k==KEY_HOME)choice=0;
            if(k==KEY_END)choice=n-1;
            if(k==KEY_PGUP||k==KEY_PGDN)choice+=k==KEY_PGUP?-rows:rows;
            choice=clamp(choice,0,max(0,n-1));top=clamp(top,max(1,choice-rows+1),max(1,choice));
            if(n&&(k==KEY_ENTER||k==KEY_SPACE)){
                open_movie(entries[choice]);v.autoplay=!choice||k==KEY_SPACE;
            }
            dirty=true;return;
        }
        if(mode!=SCREENING)return;
        if(k==KEY_SPACE||k==KEY_ENTER)play();
        if(k==KEY_HOME)seek(0);
        if(k==KEY_END)seek(movie.milliseconds);
        if(k==KEY_M)mute();
        if(k==KEY_F){v.fill=!v.fill;dirty=true;}
        if(k==KEY_S&&(e.mods&MOD_CTRL))capture_frame();
        if(k==KEY_UP||k==KEY_DOWN)sound_level(level+(k==KEY_DOWN?-5:5));
        if(k==KEY_LEFT||k==KEY_RIGHT){
            int dir=k==KEY_LEFT?-1:1;
            if(e.mods&MOD_CTRL)step_frame(dir);
            else seek((int)v.position+dir*5000);
        }
        if(k==KEY_COMMA||k==KEY_DOT)step_frame(k==KEY_COMMA?-1:1);
        return;
    }
    if(e.type==EV_SCROLL){
        if(mode==LIBRARY){top+=e.scroll;dirty=true;}
        else if(mode==SCREENING)sound_level(level-5*e.scroll);
        return;
    }
    if(mode==SCREENING&&((e.type==EV_PRESS&&e.button==1)||e.type==EV_MOVE)){
        int x=clamp(e.x-h.r.x,0,h.r.w);
        if(h.action==SEEK)seek((u64)x*movie.milliseconds/max(1,h.r.w));
        if(h.action==AUDIO)sound_level(100*x/max(1,h.r.w));
    }
    if(e.type!=EV_RELEASE||e.button!=1)return;
    if(h.action==BACK){video_close();dirty=true;return;}
    if(h.action==IMPORT){launch(APP_TRANSFER,-1);return;}
    if(h.action==CHOOSE&&mode==LIBRARY){
        int n=titles();
        for(int i=0;i<n;i++)if(entries[i]==h.index){choice=i;open_movie(h.index);v.autoplay=!i;break;}
        return;
    }
    if(mode!=SCREENING)return;
    switch(h.action){
        case FULL:video_toggle();break;
        case FIT:v.fill=!v.fill;dirty=true;break;
        case MUTE:mute();break;
        case CAPTURE:capture_frame();break;
        case VIEW:case PLAY:play();break;
        case SKIP:if(abs_i(h.index)==1)step_frame(h.index);else seek((int)v.position+h.index);break;
    }
}
