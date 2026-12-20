/* Kumsal. A cellular sandbox with conservative, local material swaps.
 * Water yields to denser grains and flows laterally; stone never moves. */
#include "draw.h"
enum {W=320,H=137,TOP=48,EMPTY=0,SAND,WATER,ROCK};
static uint8_t field[H][W],shade[H][W],updated[H][W];
static uint32_t seed=583117u;
static int brush=1,radius=5,clock_step;
static bool pause;
static int rnd(int n){return random_next(&seed)%(unsigned)n;}
static void set(int x,int y,int kind){
    if((unsigned)x>=W||(unsigned)y>=H)return;
    field[y][x]=kind;shade[y][x]=rnd(64);
}
static void init(bool clear){
    for(int y=0;y<H;y++)for(int x=0;x<W;x++)set(x,y,EMPTY);
    if(clear)return;
    for(int x=0;x<W;x++){
        float hills=6*sine(.081f*x)+4*sine(.037f*x+.11f);
        int level=126-abs_i(x-163)/3+(int)hills;
        for(int y=0;y<H;y++){
            if(y>level)set(x,y,SAND);
            else if(y>97)set(x,y,WATER);
        }
    }
    for(int y=0;y<H;y++)for(int x=0;x<W;x++){
        int dx=x-86,dy=y-67;
        int e=dx*dx+dy*dy;
        if(e>1075&&e<1450&&dy>11&&dx<28)set(x,y,ROCK);
        if(e<1120&&dy>23&&dx<24)set(x,y,WATER);
        dx=x-228;dy=y-60;
        if(dx*dx+dy*dy<400&&dy>8)set(x,y,ROCK);
        if(abs_i(dx)+11<dy&&dy<=8+20&&dy>10&&y<86)set(x,y,ROCK);
    }
    for(int i=0;i<500;i++){
        int x=228+rnd(47)-23,y=32+rnd(35);
        set(x,y,rnd(5)?SAND:WATER);
    }
}
static bool swap(int x,int y,int tx,int ty,int mat){
    if((unsigned)tx>=W||(unsigned)ty>=H||updated[ty][tx])return false;
    int other=field[ty][tx];
    if(other!=EMPTY&&!(mat==SAND&&other==WATER))return false;
    uint8_t light=shade[ty][tx];shade[ty][tx]=shade[y][x];shade[y][x]=light;
    field[y][x]=other;field[ty][tx]=mat;
    updated[y][x]=updated[ty][tx]=1;
    return true;
}
static void simulate(void){
    for(int y=0;y<H;y++)for(int x=0;x<W;x++)updated[y][x]=0;
    for(int y=H-1;y>=0;y--){
        int side=rnd(2);
        for(int i=0;i<W;i++){
            int x=side?i:W-1-i;
            int mat=field[y][x];
            if(mat==EMPTY||mat==ROCK||updated[y][x])continue;
            int dx=rnd(2)?1:-1;
            if(swap(x,y,x,y+1,mat)||swap(x,y,x+dx,y+1,mat)||swap(x,y,x-dx,y+1,mat))continue;
            if(mat==WATER){
                int n=1+rnd(4);
                for(int j=0;j<2;j++){
                    int k=0;
                    while(k<n){
                        int nx=x+(k+1)*dx;
                        if((unsigned)nx>=W||field[y][nx]!=EMPTY||updated[y][nx])break;
                        k++;
                        if(y+1<H&&!field[y+1][nx])break;
                    }
                    if(k){swap(x,y,x+k*dx,y,WATER);break;}
                    dx=-dx;
                }
            }
        }
    }
    clock_step=(clock_step+1)%2048;
}
static void scatter(void){
    int x=pruva->x/2,y=(pruva->y-TOP)/2;
    if(!over(0,TOP,PVA_W,H*2)||!(pruva->buttons||pruva->pressed))return;
    int kind=((pruva->buttons|pruva->pressed)&2)?0:brush;
    for(int j=-radius;j<=radius;j++)for(int i=-radius;i<=radius;i++){
        if(i*i+j*j>radius*radius)continue;
        if(kind==ROCK||!kind||!rnd(3))set(x+i,y+j,kind);
    }
}
static void landscape(void){
    for(int y=0;y<H*2;y++){
        Color col=y<155?mix(0x132353,0x9862a2,y*205/155):mix(0x7d5694,0xf6ad92,(y-155)*256/119);
        rect(0,y+TOP,640,1,col);
    }
    uint32_t stars=6721945;
    for(int i=0;i<145;i++){
        int x=random_next(&stars)%640,y=random_next(&stars)%176+TOP;
        blend(x,y,0xfff8df,80+(random_next(&stars)%131));
    }
    dot(122,122,24,0xffdcc6);
    for(int y=-50;y<51;y++)for(int x=-50;x<51;x++){
        int q=2500-y*y-x*x;if(q>0)blend(122+x,122+y,0xffbd9d,q/29);
    }
    for(int x=0;x<640;x++){
        int y=(int)(181+24*sine(.014f*x)+10*cosine(.038f*x)+4*sine(.063f*x));
        rect(x,y+TOP,1,274-y,0x795284);
        y=(int)(208+35*sine(.012f*x+2)+14*cosine(.035f*x));
        rect(x,y+TOP,1,274-y,0x4d4278);
    }
    for(int y=0;y<H;y++)for(int x=0;x<W;x++){
        int m=field[y][x],v=shade[y][x];if(!m)continue;
        int upper=!y?0:field[y-1][x];
        Color c;
        if(m==ROCK)c=mix(0x444560,0xb4a9bd,upper!=m?241:41+v);
        else if(m==SAND){
            int t=upper!=SAND?220+v:80+v+(H-y)*2;
            c=mix(0xc26945,0xffe298,t);
            if(upper==WATER)c=mix(c,0x4c3554,65);
        }else{
            int t=upper==EMPTY?230:clamp(41+v/2+(H-y)*2,36,176);
            c=mix(0x1159be,0x66fff5,t);
            if(upper==WATER&&(x+clock_step+y*3)%61<8&&y%5==1)c=mix(c,0xade8ff,78);
        }
        int yp=TOP+y*2;
        view->pixels[yp][x*2]=view->pixels[yp+1][x*2]=c;
        view->pixels[yp][x*2+1]=view->pixels[yp+1][x*2+1]=c;
    }
}
/* All particle material and colour information fits into one byte per
 * cell. Keep the PRNG state as well so a paused simulation can continue. */
typedef struct {
    uint32_t version,rng;
    uint16_t tick;
    uint8_t material,brush_size;
    uint8_t cells[H][W];
} Map;
_Static_assert(sizeof(Map)<=PVA_STORE_SIZE,"One application save");
static uint64_t message_end;
static const char *message;
static void notify(const char *m){message=m;message_end=pruva->ms+2700;}
static void save(void){
    if(pruva->store_capacity<sizeof(Map)){notify("Kayıt desteklenmiyor");return;}
    Map *m=(Map*)pruva_record;
    m->version=1;m->rng=seed;m->tick=clock_step;m->material=brush;m->brush_size=radius;
    for(int y=0;y<H;y++)for(int x=0;x<W;x++)m->cells[y][x]=field[y][x]|(shade[y][x]<<2);
    unsigned status=save_record(sizeof *m);
    notify(status==PVA_SAVE_QUEUED?"Oturuma kaydedildi":status==PVA_SAVE_MEMORY?"Geçici belleğe kaydedildi":
           status==PVA_SAVE_BUSY?"Biraz bekleyip tekrar kaydet":"Kayıt yapılamadı");
}
static bool load(unsigned bytes){
    if(bytes!=sizeof(Map))return false;
    const Map *m=(const Map*)pruva_record;
    if(m->version!=1||!m->rng||m->tick>2047||m->material>ROCK||m->brush_size<2||m->brush_size>11)
        return false;
    seed=m->rng;clock_step=m->tick;brush=m->material;radius=m->brush_size;
    for(int y=0;y<H;y++)for(int x=0;x<W;x++){
        field[y][x]=m->cells[y][x]&3;
        shade[y][x]=m->cells[y][x]>>2;
    }
    pause=true;notify("Kayıt açıldı   ·   Başlatmak için boşluk");return true;
}
static void tools(void){
    rect(0,0,640,TOP,0x121e36);rect(0,TOP+H*2,640,38,0x101a31);
    static const char *names[]={"Kum","Su","Kaya","Silgi"};
    static const Color colors[]={0xffc86b,0x45d8fe,0xc5b5da,0xfa839c};
    for(int i=0;i<4;i++){
        int x=10+80*i;
        bool selected=brush==(i+1)%4;
        pill(x,9,74,30,9,selected?0x344666:0x1c2944);
        dot(x+15,24,5,colors[i]);
        label(x+28,24,1,0,selected?0xffffff:0xb2c4e3,names[i]);
    }
    pill(343,9,28,30,9,0x273958);pill(414,9,28,30,9,0x273958);
    label(357,24,2,1,0xffffff,"−");label(428,24,2,1,0xffffff,"+");
    dot(392,24,radius,colors[(brush+3)%4]);
    pill(458,9,91,30,9,0x273958);
    label(503,24,1,1,0xffffff,pause?"Başlat":"Duraklat");
    pill(557,9,74,30,9,0x273958);label(594,24,1,1,0xffffff,"Temizle");
    label(16,341,0,0,0xb5c8ed,pruva->ms<message_end?message:"Sürükle   ·   Sağ tıkla sil   ·   R   Baştan başla");
    pill(364,328,130,26,9,0x223150);pill(501,328,129,26,9,0x303f64);
    label(429,341,0,1,0xc1dcff,"Aç   Ctrl + O");
    label(565,341,0,1,0xe8f3ff,"Kaydet   Ctrl + S");
}
void pruva_main(void){
    init(false);pause=pruva->reduced_motion;load(pruva->saved_bytes);
    for(;;){
        int k=pruva->key;
        bool save_now=(k==22&&(pruva->mods&PVA_CONTROL))||((pruva->pressed&1)&&over(501,328,129,26));
        if((k==18&&(pruva->mods&PVA_CONTROL))||((pruva->pressed&1)&&over(364,328,130,26))){
            if(!load(restore_record()))notify("Kayıt bulunamadı");
        }
        if(k>=30&&k<34)brush=(k-29)%4;
        if(k==44)pause=!pause;
        if(k==21)init(false);
        if(k==76)init(true);
        if(pruva->pressed&1){
            for(int i=0;i<4;i++)if(over(10+80*i,9,74,30))brush=(i+1)%4;
            if(over(343,9,28,30))radius-=2;
            if(over(414,9,28,30))radius+=2;
            if(over(458,9,91,30))pause=!pause;
            if(over(557,9,74,30))init(true);
        }
        radius=clamp(radius-pruva->scroll,2,11);
        scatter();
        if(!pause)for(int i=0;i<3;i++)simulate();
        if(save_now)save();
        view->count=0;landscape();tools();
        present_frame(pause&&!pruva->buttons?350:29);
    }
}
