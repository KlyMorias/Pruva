#include "apps.h"
#include "picker.h"
#include "sound.h"

enum {NOTE=1,PLAY,LOOP,TEMPO,SAVE,CLEAR,PRESET,SOUND};
static int tempo=110,step,selected;
static bool playing,loop=true,recorded;
static u64 next_beat;
static const int hz[]={262,294,330,349,392,440,494,523};
static const u8 midi_key[]={60,62,64,65,67,69,71,72};
static const char *note_names[]={"Do","Re","Mi","Fa","Sol","La","Si","Do"};
static const u8 patterns[][16]={
    {1,0,3,5,6,5,3,0,4,3,2,0,3,5,1,0},
    {6,8,7,5,6,0,3,4,6,5,3,0,2,3,5,6},
    {1,2,3,0,5,3,4,2,5,6,8,7,6,4,3,2}
};
static const char *names[]={"İmbat","Vira","Kıyı"};
static u8 seq[16];
static int duration(void){return 30000/tempo;}
void music_stop(void){playing=false;step=0;sound_quiet();dirty=true;}
static void play_step(void){
    int p=seq[step];if(p) sound_play(hz[p-1],duration()*84/100);else sound_quiet();
    next_beat=now+duration();dirty=true;
}
void music_tick(void){
    if(!playing||now<next_beat)return;
    if(++step>=16){
        if(!loop){music_stop();return;}
        step=0;
    }
    play_step();
}
static void start(void){
    if(playing){music_stop();return;}
    if(prefs.muted){toast(S_MUTE,"Ses kapalı. Hoparlör simgesinden açabilirsin.");return;}
    playing=true;step=0;play_step();
}
/* Export a conventional type-0, one-track MIDI file. The reader accepts
 * the fixed 16-step, eight-pitch pattern produced here. */
enum {MID_LEN=22+7+16*8+4};
static const u8 head[26]={'M','T','h','d',0,0,0,6,0,0,0,1,0,96,'M','T','r','k',0,0,0,MID_LEN-22,0,255,81,3};
static const char *save_pattern(int i,int parent,const char *name){
    (void)i;
    char fname[FS_NAME];
    if(name_suffix(name,".mid"))COPY(fname,name);
    else if(strlen(name)>FS_NAME-5)return "Daha kısa bir ad seç.";
    else FMT(fname,"%s.mid",name);
    if(!valid_name(fname)||fs_find(parent,fname)>=0)return "Geçerli ve farklı bir ad seç.";
    u8 data[MID_LEN]={0};memcpy(data,head,sizeof head);
    u32 us=60000000/tempo;
    data[26]=us>>16;data[27]=us>>8;data[28]=us;
    for(int j=0;j<16;j++){
        u8 *p=data+29+8*j;
        p[1]=0x90;p[2]=seq[j]?midi_key[seq[j]-1]:60;p[3]=seq[j]?86:0;
        p[4]=48;p[5]=0x80;p[6]=p[2];
    }
    data[MID_LEN-3]=255;data[MID_LEN-2]=0x2f;
    int id=fs_create(parent,NODE_SONG,fname);
    if(id<0||!fs_write(id,data,MID_LEN)){
        if(id>=0){fs_trash(id);fs_remove(id);}
        return "Klasörde yeterli yer yok.";
    }
    if(volume&&!fs_save())toast(S_WARNING,"MIDI dosyası bellekte kaldı.");
    else toast(S_CHECK,"MIDI dosyası kaydedildi.");
    return NULL;
}
static void save_dialog(void){
    char name[FS_NAME];
    if(fs_spare_name(FS_MUSIC,"İlk melodi.mid",name))picker_save(0,NODE_SONG,FS_MUSIC,name,save_pattern);
}
static void choose(int i){
    music_stop();memcpy(seq,patterns[i],16);selected=i;recorded=true;tempo=110+10*i;
}
void music_begin(int arg){
    if(!recorded)choose(0);
    Node *n=node(arg);
    if(n&&n->type==NODE_SONG&&n->len==MID_LEN){
        const u8 *p=fs_data(arg);
        if(!p||memcmp(p,head,sizeof head))return;
        int us=(p[26]<<16)|(p[27]<<8)|p[28];if(!us)return;
        music_stop();tempo=clamp((60000000+us/2)/us,50,200);
        for(int j=0;j<16;j++){
            seq[j]=0;
            if(p[29+8*j+3])for(int k=0;k<8;k++)if(p[29+8*j+2]==midi_key[k])seq[j]=k+1;
        }
        selected=-1;
    }
}
void music_draw(Rect r){
    int x=r.x+22,y=r.y+16,w=r.w-44;
    for(int i=0;i<3;i++)chip(box(x+i*86,y,82,36),PRESET,i,names[i],selected==i);
    tool(box(x+w-200,y,36,36),SOUND,0,prefs.muted?S_MUTE:S_SOUND,sound_name(),!prefs.muted);
    tool(box(x+w-160,y,36,36),CLEAR,0,S_TRASH,"Temizle",false);
    btn(box(x+w-119,y,119,36),SAVE,0,"Kaydet",S_SAVE,false,false);
    int cw=(w-43)/16,ch=(r.h-166)/8;
    int gx=x+42,gy=y+58;
    for(int row=0;row<8;row++){
        int pitch=8-row,py=gy+row*ch;
        text(x+2,py+ch/2-1,M12,th.subtle,note_names[pitch-1]);
        for(int j=0;j<16;j++){
            Rect key=box(gx+j*cw,py,cw-4,ch-4);
            int id=row*16+j;
            Color col=seq[j]==pitch?mix(0xcb4bd2,0x178cf8,row*32):j%4?th.field:th.hover;
            if(playing&&step==j)col=mix(col,0x22d4ad,seq[j]==pitch?185:71);
            if(is_hot(NOTE,id))col=mix(col,th.accent,92);
            rounded(key,6,col,255);hit(key,NOTE,id);
            if(j==step&&playing)border(key,6,0x0bc49e,160);
        }
    }
    for(int i=0;i<16;i++)circle(gx+i*cw+cw/2-2,gy+ch*8+8,i==step?4:2,i==step?th.accent:th.line,255);
    int fy=bottom(r)-60;
    btn(box(x,fy,130,40),PLAY,0,playing?"Durdur":"Çal",playing?S_STOP:S_PLAY,true,false);
    tool(box(x+139,fy+2,36,36),LOOP,0,S_REFRESH,"Tekrarla",loop);
    tool(box(x+w-174,fy+2,36,36),TEMPO,-5,S_MINIMIZE,"Yavaşlat",false);
    char s[28];FMT(s,"%d BPM",tempo);center(x+w-87,fy+20,B14,th.ink,s);
    tool(box(x+w-36,fy+2,36,36),TEMPO,5,S_PLUS,"Hızlandır",false);
    if(w>510)center(x+w/2,fy+20,M12,th.subtle,sound_name());
}
void music_event(Event e,Hit h){
    if(e.type==EV_KEY){
        if(e.key==KEY_SPACE)start();
        if(e.key>=KEY_1&&e.key<=KEY_8){
            int idx=e.key-KEY_1;
            if(!playing){seq[step]=idx+1;step=(step+1)%16;selected=-1;}
            sound_play(hz[idx],250);dirty=true;
        }
        if(e.key==KEY_O&&(e.mods&MOD_CTRL))picker_open(APP_MUSIC,NODE_SONG,FS_MUSIC);
        if(e.key==KEY_S&&(e.mods&MOD_CTRL))save_dialog();
        return;
    }
    if(e.type!=EV_RELEASE||e.button!=1)return;
    dirty=true;
    switch(h.action){
        case NOTE:{
            int j=h.index%16,n=8-h.index/16;
            seq[j]=seq[j]==n?0:n;
            if(!playing&&seq[j])sound_play(hz[n-1],180);
            selected=-1;break;}
        case PRESET:choose(h.index);break;
        case SOUND:prefs.muted=!prefs.muted;fs_change();if(prefs.muted)music_stop();break;
        case PLAY:start();break;
        case LOOP:loop=!loop;break;
        case TEMPO:tempo=clamp(tempo+h.index,50,200);break;
        case CLEAR:music_stop();memset(seq,0,16);selected=-1;break;
        case SAVE:save_dialog();break;
    }
}
