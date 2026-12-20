/* Yörünge. An interactive, schematic solar system. Circular paths use
 * the real sidereal periods, with deliberately compressed orbital radii. */
#include "draw.h"
typedef struct {
    const char *name,*type,*distance,*year,*diameter;
    float period,phase;
    int radius,size;
    Color high,low;
} Planet;
static const Planet bodies[]={
    {"Merkür","Kayalık gezegen","57,9 milyon km","88 gün","4.879 km",87.969f,4.40f,33,3,0xf5ddd1,0x948685},
    {"Venüs","Kayalık gezegen","108,2 milyon km","225 gün","12.104 km",224.70f,3.18f,50,5,0xffedaa,0xd17843},
    {"Dünya","Kayalık gezegen","149,6 milyon km","365,25 gün","12.742 km",365.256f,1.75f,71,6,0x7eedff,0x1750ab},
    {"Mars","Kayalık gezegen","227,9 milyon km","687 gün","6.779 km",686.98f,6.20f,92,4,0xffc192,0xbb4b35},
    {"Jüpiter","Gaz devi","778,5 milyon km","11,86 yıl","139.820 km",4332.59f,.60f,118,11,0xffebd1,0xc07755},
    {"Satürn","Gaz devi","1,43 milyar km","29,46 yıl","116.460 km",10759.22f,.87f,144,9,0xffe9ad,0xd29361},
    {"Uranüs","Buz devi","2,87 milyar km","84 yıl","50.724 km",30688.5f,5.47f,170,7,0xb5fffc,0x3397ac},
    {"Neptün","Buz devi","4,50 milyar km","164,8 yıl","49.244 km",60182.0f,5.32f,195,7,0x8faaff,0x3345c6}
};
enum {CX=216,CY=177,SW=432};
static const float tau=6.28318531f;
static Color sky[PVA_H/2][SW/2];
static uint32_t seed=49271;
static int target=5,px[8],py[8],rate=1;
static bool pause;
static float elapsed;
static int elapsed_days(void){
    int y=pruva->year,mon=pruva->month,day=pruva->day;
    static const int start[]={0,31,59,90,120,151,181,212,243,273,304,334};
    return (y-2000)*365+(y-1997)/4+start[clamp(mon-1,0,11)]+(y%4==0&&mon>2)+day-1;
}
static void init_sky(void){
    for(int y=0;y<PVA_H/2;y++)for(int x=0;x<SW/2;x++){
        int a=x-56,b=y-32,c=x-131,d=y-122;
        Color col=mix(0x090f22,0x31336f,max(0,135-(a*a+b*b)/46));
        col=mix(col,0x123d67,max(0,115-(c*c+d*d)/49));
        col=mix(col,0x574063,max(0,46-abs_i(x+y*2-279)/2));
        sky[y][x]=col;
    }
}
static void glow(int x,int y,int radius,Color c,int power){
    int rr=radius*radius;
    for(int j=-radius;j<=radius;j++)for(int i=-radius;i<=radius;i++){
        int d=rr-i*i-j*j;
        if(d>0){int a=d*256/rr;blend(x+i,y+j,c,(a*a*power)>>16);}
    }
}
static void ellipse(int cx,int cy,int w,int h,Color c,int alpha,int count){
    for(int i=0;i<count;i++){
        float a=tau*i/count;
        float x=cx+w*cosine(a),y=cy+h*sine(a);
        int ix=(int)x,iy=(int)y;
        int q=(int)((x-ix)*256),p=(int)((y-iy)*256);
        blend(ix,iy,c,alpha*(256-q)*(256-p)/65536);
        blend(ix+1,iy,c,alpha*q*(256-p)/65536);
        blend(ix,iy+1,c,alpha*(256-q)*p/65536);
        blend(ix+1,iy+1,c,alpha*q*p/65536);
    }
}
static void rings(int cx,int cy,int r,bool front){
    for(int i=0;i<r*2/3;i++){
        int brightness=i*100/r;
        if(brightness>37&&brightness<42)continue;
        int a=brightness<20?120:brightness>58?86:190;
        Color col=i%5==1?0xaf8f78:0xf6d1a2;
        int w=r*5/4+i;
        for(int k=0;k<260;k++){
            float t=k*3.141593f/260;
            int dx=(int)(cosine(t)*w),dy=(int)(sine(t)*w*.21f);
            blend(cx+dx,cy-dx*34/100+(front?dy:-dy),col,a);
        }
    }
}
static void sphere(int p,int x,int y,int r){
    Planet b=bodies[p];
    glow(x,y,r*3/2,b.low,80);
    if(p==5)rings(x,y,r,false);
    for(int v=-r;v<=r;v++)for(int u=-r;u<=r;u++){
        int n=r*r-u*u-v*v;
        if(n<0)continue;
        float dx=(float)u/r,dy=(float)v/r,dz=root((float)n)/r;
        float lat=dy+.29f*dx+.13f*(1-dz);
        float lon=dx+.5f*dz;
        int light=(int)(230*(-dx*.62f-dy*.48f+dz*.67f));
        int stripe=(int)(126+42*sine(43*lat)+65*sine(17*lat+.65f)+22*sine(86*lat));
        int noise=(random_next(&seed)&63)-31;
        Color base=mix(b.low,b.high,stripe+noise/3);
        if(p<=3){
            float land=sine(12*lat+4*cosine(6*lon))+sine(14*lon+2*sine(9*lat))+cosine(18*dy+6*lon);
            base=mix(b.low,b.high,117+(int)(43*land)+noise);
            if(p==2){
                base=land>.4f?mix(0x317968,0xc8cf7b,(int)(land*87)):mix(0x1359b7,0x18b8e7,(int)(dy*150+80));
                float clouds=sine(25*dy+3*sine(4*lon))+cosine(20*lat+8*lon);
                if(clouds>1.1f)base=mix(base,0xf6fbff,noise+165);
                if(lat>.88f||lat<-.83f)base=0xd7f5ff;
            }
            if(p==3&&lat<-.86f)base=0xffdbbb;
        }
        if(p==4&&(u-12)*(u-12)+3*(v-5)*(v-5)<60)base=0xcf6750;
        if(p>=6)base=mix(b.low,b.high,125-v*88/r+stripe/5);
        Color out=mix(0x0e112a,base,14+light);
        if(dz<.32f)out=mix(out,b.high,clamp((int)((.32f-dz)*light*2),0,161));
        pixel(x+u,y+v,out);
    }
    if(p==5)rings(x,y,r,true);
}
static void solar(void){
    for(int y=0;y<PVA_H;y++)for(int x=0;x<SW;x++)view->pixels[y][x]=sky[y>>1][x>>1];
    seed=981859;
    for(int i=0;i<640;i++){
        int x=random_next(&seed)%SW,y=random_next(&seed)%360;
        int strength=random_next(&seed)%149+35;
        if(i%49==0){
            glow(x,y,5,0x67ccff,90);
            rect(x-1,y,3,1,0xd2ecff);rect(x,y-1,1,3,0xeef4ff);
        }else blend(x,y,0xd4eaff,strength);
    }
    for(int i=7;i>=0;i--){
        Planet p=bodies[i];
        int a=p.radius,b=a*65/100;
        float angle=p.phase+tau*elapsed/p.period;
        px[i]=CX+(int)(cosine(angle)*a);
        py[i]=CY+(int)(sine(angle)*b);
        ellipse(CX,CY,a,b,i==target?p.high:0x97bde1,i==target?135:49,max(230,9*a));
    }
    glow(CX,CY,48,0xfb7234,92);glow(CX,CY,25,0xffad45,170);
    dot(CX,CY,14,0xffb04a);dot(CX-1,CY-1,12,0xffde7e);dot(CX-3,CY-3,8,0xffefc5);
    for(int i=0;i<8;i++){
        int x=px[i],y=py[i],s=bodies[i].size;
        if(i==target){
            glow(x,y,24,bodies[i].high,65);
            ellipse(x,y,s+9,s+9,0xffffff,186,164);
        }
        sphere(i,x,y,s);
    }
    label(22,22,3,0,0xf4f9ff,"Güneş sistemi");
    label(410,21,0,2,0x92a9ca,"ŞEMATİK");
    pill(15,321,100,28,10,0x253651);
    label(65,335,1,1,0xe7f1ff,pause?"Oynat":"Duraklat");
    static const char *speeds[]={"1 gün/sn","10 gün/sn","100 gün/sn","1 yıl/sn"};
    pill(123,321,100,28,10,0x253651);
    label(173,335,1,1,0xe7f1ff,speeds[rate]);
    label(408,335,0,2,0xb3cae9,"1 – 8  Gezegen seç");
}
static void info(void){
    Planet b=bodies[target];
    rect(SW,0,PVA_W-SW,PVA_H,0x101b31);
    rect(SW,0,1,PVA_H,0x2c3c5c);
    seed=9117;sphere(target,535,76,41);
    label(535,148,5,1,0xffffff,b.name);
    label(535,173,1,1,b.high,b.type);
    const char *names[]={"Güneş’e uzaklık","Yörünge süresi","Ortalama çap"};
    const char *values[]={b.distance,b.year,b.diameter};
    for(int i=0;i<3;i++){
        label(455,203+39*i,0,0,0x9fb2d5,names[i]);
        label(455,220+39*i,2,0,0xf1f6ff,values[i]);
    }
    pill(453,321,40,28,10,0x243656);pill(579,321,40,28,10,0x243656);
    label(473,335,2,1,0xe4eeff,"←");label(599,335,2,1,0xe4eeff,"→");
    char ix[]="1 / 8";ix[0]+=target;
    label(536,335,1,1,0x9fb2d5,ix);
}
void pruva_main(void){
    init_sky();elapsed=elapsed_days();pause=pruva->reduced_motion;
    uint64_t last=pruva->ms;
    for(;;){
        int delta=min((int)(pruva->ms-last),250);
        last=pruva->ms;
        int key=pruva->key;
        if(key>=30&&key<=37)target=key-30;
        if(key==80)target=(target+7)%8;
        if(key==79)target=(target+1)%8;
        if(key==44)pause=!pause;
        if(key==82)rate=(rate+1)%4;
        if(key==81)rate=(rate+3)%4;
        if(pruva->pressed&1){
            if(over(15,321,100,28))pause=!pause;
            if(over(123,321,100,28))rate=(rate+1)%4;
            if(over(453,321,40,28))target=(target+7)%8;
            if(over(579,321,40,28))target=(target+1)%8;
            int best=18*18;
            for(int i=0;i<8;i++){
                int dx=pruva->x-px[i],dy=pruva->y-py[i];
                int d=dx*dx+dy*dy;
                if(d<best){target=i;best=d;}
            }
        }
        const int rates[]={1,10,100,365};
        if(!pause)elapsed+=rates[rate]*delta*.001f;
        view->count=0;solar();info();
        present_frame(pause?1200:38);
    }
}
