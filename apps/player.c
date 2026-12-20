#include "apps.h"
#include "picker.h"
#include "sound.h"
#include "decoder.h"

enum {TRACK=1,IMPORT,PLAY,PREVIOUS,NEXT,REPEAT,LEVEL,MUTE,SEEK};
enum {BINS=384};
static int track,top,rows;
static bool playing,repeat,indexing,autoplay,failed;
static int format;
static const char *format_name(void){return format==MEDIA_MP3?"MP3":format==MEDIA_FLAC?"FLAC":"WAV";}
static Wave wave;
static u32 revision;
static u64 position,refresh;
static int peaks[BINS],maximum;

static bool is_audio(int id){
    Node *n=node(id);
    return id>=FS_FIRST&&n&&n->type==NODE_AUDIO&&!fs_child(FS_TRASH,id);
}
static int tracks(int *list){
    int n=0;list[n++]=0;
    for(int i=FS_FIRST;i<FS_MAX;i++)if(is_audio(i))list[n++]=i;
    return n;
}
static const u8 *source(int id,size_t *n){
    if(!id)return demo_wave(n);
    if(!is_audio(id))return NULL;
    *n=node(id)->len;return fs_data(id);
}
static bool available(void){return !track||(is_audio(track)&&revision==file_revision[track]);}
static int volume_level(void){return prefs.player_level?clamp(prefs.player_level-1,0,100):80;}
static u64 length(void){return (u64)wave.frames*PCM_OUT;}
enum { PERIOD=1024, WINDOW_FRAMES=PERIOD*2+2 };
static bool partial(int id,const Wave *w,u32 first,u32 limit,u8 *bytes,Wave *window){
    if(first>=w->frames)return false;
    int stride=w->channels*(w->depth/8);
    *window=*w;window->data=0;window->frames=min(w->frames-first,limit);
    return fs_read_at(id,w->data+first*stride,bytes,window->frames*stride);
}
/* Fold samples already fetched for playback into a bounded envelope. This
 * keeps the rest of a compressed track on disk until it is requested. */
static void add_peaks(const u8 *data,const Wave *slice,u32 first){
    u32 last=first+slice->frames;
    int bin=(u64)first*BINS/wave.frames;
    for(;bin<BINS;bin++){
        u32 a=(u64)bin*wave.frames/BINS;
        if(a>=last)break;
        u32 b=(u64)(bin+1)*wave.frames/BINS;
        int value=wave_peak(data,slice,max(a,first)-first,min(last,max(a+1,b))-first);
        peaks[bin]=max(peaks[bin],value);maximum=max(maximum,value);
    }
}
static bool produce(i16 *out,int frames){
    u8 local[WINDOW_FRAMES*4];
    size_t size=0;
    bool streamed=fs_chunked(track);
    const u8 *data=(streamed||format)?local:source(track,&size);
    int done=0;
    if(!available()||!data||!wave.frames)goto error;
    while(done<frames){
        int count=min(frames-done,PERIOD);
        Wave slice=wave;
        u64 base=0;
        if(format){
            u32 first=position/PCM_OUT;
            data=decoder_window(first,&slice);
            if(!data)goto error;
            add_peaks(data,&slice,first);
            base=(u64)first*PCM_OUT;
        }else if(streamed){
            u32 first=position/PCM_OUT;
            if(!partial(track,&wave,first,WINDOW_FRAMES,local,&slice))goto error;
            base=(u64)first*PCM_OUT;
        }
        u64 phase=position-base;
        int got=wave_render(data,&slice,&phase,volume_level(),out+done*2,count);
        if(!got)goto error;
        position=base+phase;done+=got;
        if(position>=length()){
            if(!repeat){
                memset(out+done*2,0,(frames-done)*4);
                playing=false;position=length();dirty=true;return false;
            }
            position=0;
        }
    }
    return true;
error:
    failed=true;playing=false;memset(out+done*2,0,(frames-done)*4);dirty=true;
    toast(S_WARNING,"Ses verisi okunamadı. Çalma durduruldu.");
    return false;
}
static void play(bool start){
    dirty=true;
    if(indexing){autoplay=start;return;}
    if(!start){
        playing=false;sound_stream(NULL);return;
    }
    if(!sound_pcm_ready()){toast(S_SOUND,"Çalmak için HD Audio veya AC’97 ses kartı gerekli.");return;}
    if(prefs.muted){toast(S_MUTE,"Önce sistem sesini aç.");return;}
    if(!available()||!wave.frames)return;
    if(position>=length())position=0;
    playing=true;
    if(!sound_stream(produce)){
        playing=false;toast(S_WARNING,"Ses çıkışı başlatılamadı.");return;
    }
    logf_("Dalga: track=%d rate=%u channels=%d bits=%d pos=%lu\n",track,wave.hz,wave.channels,wave.depth,position/PCM_OUT);
}
static bool select_track(int id,bool start){
    Wave w={0};
    size_t n=0;const u8 *p=NULL;
    bool streamed=fs_chunked(id);
    int levels[BINS],peak=1;
    int type=MEDIA_WAV;
    if(id){
        u8 header[FS_CHUNK];
        if(!is_audio(id))goto fail;
        n=node(id)->len;
        int count=min(sizeof header,n);
        if(!fs_read_at(id,0,header,count))goto fail;
        if(n<4||memcmp(header,"RIFF",4)){
            type=audio_format(header,count,n);
            if(type<=MEDIA_WAV)goto fail;
        }else if(streamed&&!wave_header(header,count,n,&w))goto fail;
    }
    if(!streamed&&!type){
        p=source(id,&n);
        if(!p||!wave_parse(p,n,&w))goto fail;
    }
    if(type)memset(levels,0,sizeof levels);
    else for(int i=0;i<BINS;i++){
        u32 first=(u64)w.frames*i/BINS,end=(u64)w.frames*(i+1)/BINS;
        if(streamed){
            /* Sample windows across the track without loading the file. */
            u8 samples[256*4];Wave part;
            if(!partial(id,&w,first,min(256,max(1,end-first)),samples,&part))goto fail;
            levels[i]=wave_peak(samples,&part,0,part.frames);
        }else levels[i]=wave_peak(p,&w,first,max(end,first+1));
        peak=max(peak,levels[i]);
    }
    indexing=false;play(false);failed=false;
    decoder_close();
    if(type){
        int status=decoder_open(id,type,&w);
        if(status==DECODE_ERROR){
            if(track)select_track(0,false);
            goto fail;
        }
        indexing=status==DECODE_INDEX;
        autoplay=start;
    }
    format=type;track=id;revision=file_revision[id];wave=w;position=0;maximum=peak;
    memcpy(peaks,levels,sizeof peaks);
    int list[FS_MAX],count=tracks(list);
    for(int i=0;i<count;i++)if(list[i]==track)top=clamp(top,i-max(1,rows)+1,i);
    if(start&&!indexing)play(true);
    dirty=true;return true;
fail:
    toast(S_WARNING,"Ses dosyası açılamadı. Biçimi ve içeriğini kontrol et.");return false;
}
static bool wants_play(void){return indexing?autoplay:playing;}
static void next(int dir){
    int list[FS_MAX],n=tracks(list);
    for(int i=0;i<n;i++)if(list[i]==track){select_track(list[(i+n+dir)%n],wants_play());return;}
    select_track(0,false);
}
void player_begin(int arg){
    rows=4;top=0;
    if(arg<FS_FIRST||!select_track(arg,true))select_track(0,false);
}
void player_tick(void){
    if(failed||!available()){select_track(0,false);return;}
    if(indexing){
        int percent=decoder_progress();
        int status=decoder_scan(&wave);
        if(status==DECODE_INDEX){if(percent!=decoder_progress())dirty=true;return;}
        indexing=false;dirty=true;
        if(status==DECODE_ERROR){
            select_track(0,false);
            toast(S_WARNING,"Parçanın dizini okunamadı.");return;
        }
        if(autoplay)play(true);
    }
    if(playing&&prefs.muted)play(false);
    bool visible=!windows[APP_PLAYER].hidden&&windows[APP_PLAYER].space==active_space;
    if(playing&&(visible||popup==POP_QUICK)&&now>=refresh){
        refresh=now+(!visible?450:prefs.reduce_motion?230:77);dirty=true;
    }
}
void player_close(void){indexing=false;play(false);decoder_close();}
static const char *name(int id){return id&&node(id)?node(id)->name:"Kıyıda";}
MediaInfo player_info(void){
    MediaInfo status={
        .title=name(track),.codec=format_name(),.loading=indexing,.playing=wants_play(),
        .fraction=indexing?decoder_progress()*10:length()?(int)(position*1000/length()):0
    };
    if(wave.hz){
        status.elapsed=position/PCM_OUT/wave.hz;
        status.duration=(wave.frames+wave.hz-1)/wave.hz;
    }
    return status;
}
void player_control(int direction){
    if(!windows[APP_PLAYER].open)launch(APP_PLAYER,-1);
    if(direction)next(direction>0?1:-1);
    else play(!wants_play());
}
static void sidebar(Rect r){
    rounded(r,15,th.sidebar,255);
    fill(box(r.x,r.y,r.w,18),th.sidebar,255);
    fill(box(right(r)-16,r.y,16,r.h),th.sidebar,255);
    fill(box(right(r)-1,r.y,1,r.h),th.line,235);
    text(r.x+20,r.y+30,B18,th.ink,"Kitaplık");
    int list[FS_MAX],n=tracks(list);
    char num[15];FMT(num,"%d",n);endtext(right(r)-21,r.y+30,B14,th.subtle,num);
    rows=max(1,(r.h-132)/59);top=clamp(top,0,max(0,n-rows));
    for(int i=0;i<rows&&top+i<n;i++){
        int id=list[top+i];
        Rect row=box(r.x+10,r.y+56+i*59,r.w-21,55);
        bool active=track==id;
        if(active||is_hot(TRACK,id))rounded(row,12,active?th.selected:th.hover,255);
        int x=row.x+9,y=cy(row);
        picture(box(x,y-18,36,36),8,id?W_GECE:W_EGE);
        if(active&&playing){
            rounded(box(x,y-18,36,36),8,0x0c1b4b,103);
            for(int k=0;k<4;k++){
                int a=prefs.reduce_motion?6:3+abs_i((int)((now/80+4*k)%13)-6);
                rounded(box(x+9+5*k,y-a,3,2*a),1,WHITE,255);
            }
        }
        trunc_text(x+46,y-9,row.w-64,B14,th.ink,name(id));
        char size[30];if(id)size_str(size,sizeof size,node(id)->len);
        text(x+46,y+11,M12,th.subtle,id?size:"Pruva  ·  Örnek");
        hit(row,TRACK,id);
    }
    if(n>rows){
        int size=(r.h-138);
        int h=max(20,size*rows/n);
        rounded(box(right(r)-7,r.y+56+(size-h)*top/(n-rows),4,h),2,th.faint,140);
    }
    btn(box(r.x+15,bottom(r)-58,r.w-30,39),IMPORT,0,"Ses içe aktar",S_DOWNLOAD,false,false);
}
static void show_time(char *s,int bytes,int seconds){fmt(s,bytes,"%d:%02d",seconds/60,seconds%60);}
static void draw_track(Rect r){
    int x=r.x,y=cy(r),bars=min(BINS,r.w/5);
    if(indexing){
        int n=decoder_progress();
        char buf[58];FMT(buf,"Parça hazırlanıyor   %%%d",n);
        text(x,r.y+14,M13,th.subtle,buf);
        rounded(box(x,y+8,r.w,6),3,th.line,255);
        rounded(box(x,y+8,max(6,n*r.w/100),6),3,th.accent,255);
        return;
    }
    int first=0,progress=length()?position*r.w/length():0;
    for(int i=0;i<bars;i++){
        int end=(i+1)*BINS/bars;
        int level=0;
        while(first<end)level=max(level,peaks[first++]);
        int high=2+level*(r.h/2-5)/max(1,maximum);
        int l=i*r.w/bars,b=(i+1)*r.w/bars;
        rounded(box(x+l,y-high,max(2,b-l-2),high*2),2,l<progress?th.accent:th.faint,l<progress?255:134);
    }
    rounded(box(x+progress-1,r.y,3,r.h),1,th.accent,255);
    if(is_hot(SEEK,0))circle(x+progress,r.y+1,4,th.accent,255);
    tip(r,SEEK,0,"Parçada konuma git");
    char buf[20];
    show_time(buf,sizeof buf,wave.hz?position/PCM_OUT/wave.hz:0);
    text(x,bottom(r)+15,M13,th.subtle,buf);
    show_time(buf,sizeof buf,wave.hz?(wave.frames+wave.hz-1)/wave.hz:0);
    endtext(right(r),bottom(r)+15,M13,th.subtle,buf);
}
void player_draw(Rect r){
    int side=clamp(r.w*30/100,194,269);
    sidebar(box(r.x,r.y,side,r.h));
    int center_x=cx(r)+side/2,w=min(r.w-side-46,724),x=center_x-w/2;
    int height=min(620,r.h),y=cy(r)-height/2+20;
    Rect hero=box(x,y,w,height-238);
    picture(hero,17,track?W_GECE:W_EGE);
    rounded(hero,17,0x0e1743,84);
    if(hero.h>=145){
        Rect badge=box(x+18,y+17,playing?104:88,27);
        rounded(badge,14,0x0b1743,133);
        circle(badge.x+15,cy(badge),4,playing?0x68fac2:0xffffff,255);
        text(badge.x+27,cy(badge),B12,WHITE,playing?"Çalınıyor":format_name());
    }
    trunc_text(x+21,bottom(hero)-57,w-42,B26,WHITE,name(track));
    char info[84];
    if(indexing)FMT(info,"%s   ·   %s",format_name(),autoplay?"Otomatik çal":"Bekletildi");
    else FMT(info,"%s   ·   %u Hz   ·   %d bit   ·   %s",format_name(),wave.hz,wave.depth,wave.channels==2?"Stereo":"Mono");
    text(x+22,bottom(hero)-25,M14,WHITE,info);
    draw_track(box(x+4,bottom(hero)+16,w-8,55));
    int by=bottom(hero)+121;
    tool(box(center_x-93,by-19,38,38),PREVIOUS,0,S_PREV,"Önceki parça",false);
    tool(box(center_x+55,by-19,38,38),NEXT,0,S_NEXT,"Sonraki parça",false);
    circle(center_x,by,is_hot(PLAY,0)?29:27,th.accent,255);
    symbol(wants_play()?S_PAUSE:S_PLAY,center_x-13,by-13,26,WHITE);
    tip(box(center_x-30,by-30,60,60),PLAY,0,wants_play()?"Duraklat · Boşluk":"Çal · Boşluk");
    tool(box(x,by-19,38,38),REPEAT,0,S_REFRESH,"Parçayı yinele · R",repeat);
    fill(box(x,by+39,w,1),th.line,191);
    int level=volume_level();
    tool(box(x,by+52,34,34),MUTE,0,prefs.muted||!level?S_MUTE:S_SOUND,"Sistem sesini değiştir · M",false);
    draw_slider(box(x+41,by+53,w-191,32),level,LEVEL);
    endtext(x+w-2,by+69,M13,th.subtle,!sound_pcm_ready()?"Ses kartı gerekli":prefs.muted?"Sessiz":sound_name());
}
static void seek(u64 to){
    position=to>length()?length():to;
    if(playing){if(position==length())play(false);else play(true);}
    dirty=true;
}
void player_seek_percent(int value){
    if(!windows[APP_PLAYER].open||indexing||!available()||!length())return;
    seek(length()*clamp(value,0,100)/100);
}
static void level(int n){
    prefs.player_level=clamp(n,0,100)+1;fs_change();dirty=true;
}
static void mute(void){
    master_mute();
    if(prefs.muted)play(false);
}
void player_event(Event e,Hit h){
    if(e.type==EV_KEY){
        u64 jump=(u64)wave.hz*PCM_OUT*3;
        switch(e.key){
            case KEY_SPACE:case KEY_ENTER:play(!wants_play());break;
            case KEY_HOME:seek(0);break;
            case KEY_END:seek(length());break;
            case KEY_LEFT:if(e.mods&MOD_CTRL)next(-1);else seek(position<jump?0:position-jump);break;
            case KEY_RIGHT:if(e.mods&MOD_CTRL)next(1);else seek(position+jump);break;
            case KEY_UP:level(volume_level()+5);break;
            case KEY_DOWN:level(volume_level()-5);break;
            case KEY_R:repeat=!repeat;dirty=true;break;
            case KEY_M:mute();break;
            case KEY_E:if((e.mods&MOD_CTRL)&&is_audio(track))launch(APP_TRANSFER,track);break;
            case KEY_O:
                if((e.mods&MOD_CTRL)&&!(e.mods&MOD_SHIFT))picker_open(APP_PLAYER,NODE_AUDIO,track>=FS_FIRST&&node(track)?node(track)->parent:FS_MUSIC);
                else launch(APP_TRANSFER,-1);
                break;
        }
    }
    if(e.type==EV_SCROLL){top+=e.scroll;dirty=true;}
    if((e.type==EV_PRESS&&e.button==1)||e.type==EV_MOVE){
        if(h.action==LEVEL)level(100*(e.x-h.r.x-7)/max(1,h.r.w-14));
        if(h.action==SEEK)seek(length()*clamp(e.x-h.r.x,0,h.r.w)/max(1,h.r.w));
    }
    if(e.type==EV_RELEASE&&e.button==1)switch(h.action){
        case TRACK:if(h.index==track)play(!wants_play());else select_track(h.index,true);break;
        case IMPORT:launch(APP_TRANSFER,-1);break;
        case PLAY:play(!wants_play());break;
        case PREVIOUS:next(-1);break;
        case NEXT:next(1);break;
        case REPEAT:repeat=!repeat;dirty=true;break;
        case MUTE:mute();break;
    }
}
