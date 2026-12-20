#include "typeface.h"
static inline u32 word(const u8 *p){return (p[0]<<8)|p[1];}
static inline u32 dword(const u8 *p){return word(p)<<16|word(p+2);}
static FontRange sub(FontRange a,u32 pos,u32 len){
    if(pos>a.size||len>a.size-pos)return (FontRange){0};
    return (FontRange){a.p+pos,len};
}
static FontRange table(FontRange file,const char *key){
    u32 count=word(file.p+4);
    for(u32 i=0;i<count;i++){
        const u8 *p=file.p+12+16*i;
        if(!memcmp(p,key,4))return sub(file,dword(p+8),dword(p+12));
    }
    return (FontRange){0};
}
static void choose_map(Typeface *f,FontRange cmap){
    if(cmap.size<4||word(cmap.p+2)>(cmap.size-4)/8)return;
    int best=0;
    for(u32 i=0;i<word(cmap.p+2);i++){
        const u8 *p=cmap.p+4+i*8;
        int platform=word(p),enc=word(p+2);
        u32 off=dword(p+4);
        FontRange tag=sub(cmap,off,6);
        if(!tag.p)continue;
        int type=word(tag.p);
        if(type!=0&&type!=4&&type!=6&&type!=12&&type!=13)continue;
        if(type>=12&&cmap.size-off<16)continue;
        FontRange map=sub(cmap,off,type>=12?dword(tag.p+4):word(tag.p+2));
        if(!map.p||map.size<6)continue;
        if(type==0&&map.size<262)continue;
        if(type==4){
            if(map.size<24)continue;
            u32 n=word(map.p+6)/2;
            if(!n||n>(map.size-16)/8)continue;
        }
        if(type==6&&(map.size<10||word(map.p+8)>(map.size-10)/2))continue;
        if(type>=12&&(map.size<16||dword(map.p+12)>(map.size-16)/12))continue;
        int priority=platform==0|| (platform==3&&(enc==1||enc==10))?8:0;
        priority+=type>=12?4:type==4?3:type==6?2:1;
        if(priority>best){f->map=map;f->format=type;best=priority;}
    }
}
bool typeface_open(Typeface *f,const void *data,u32 size){
    if(!f||!data||size<12||size>(32u<<20))return false;
    FontRange file={data,size};
    if(dword(data)!=0x10000&&memcmp(data,"true",4))return false;
    u32 count=word(file.p+4);
    if(count>512||count>(size-12)/16)return false;
    *f=(Typeface){0};
    FontRange head=table(file,"head"),maxp=table(file,"maxp"),hhea=table(file,"hhea");
    if(head.size<54||maxp.size<6||hhea.size<36)return false;
    f->units=word(head.p+18);f->count=word(maxp.p+4);f->hcount=word(hhea.p+34);
    f->ascent=word(hhea.p+4);f->descent=word(hhea.p+6);
    f->x0=word(head.p+36);f->y0=word(head.p+38);f->x1=word(head.p+40);f->y1=word(head.p+42);
    if(!f->count||!f->hcount||f->hcount>f->count||f->units<16||f->units>16384||word(head.p+50)>1)return false;
    f->long_offsets=word(head.p+50);
    f->metrics=table(file,"hmtx");f->locations=table(file,"loca");f->shapes=table(file,"glyf");
    if(f->metrics.size<f->hcount*4u||!f->shapes.p||
       f->locations.size<(f->count+1u)*(f->long_offsets?4:2))return false;
    choose_map(f,table(file,"cmap"));
    return true;
}
int typeface_index(const Typeface *f,u32 c){
    if(!f||!f->map.p||c>0x10ffff)return 0;
    const u8 *m=f->map.p;
    u32 gid=0;
    if(f->format==0){
        if(c<256)gid=m[6+c];
    }else if(f->format==6){
        u32 index=c-word(m+6);
        if(index<word(m+8))gid=word(m+10+index*2);
    }else if(f->format==4){
        u32 n=word(m+6)/2,l=0,h=n;
        while(l<h){
            u32 mid=(l+h)/2;
            if(c>word(m+14+mid*2))l=mid+1;else h=mid;
        }
        if(l==n)return 0;
        u32 start=word(m+16+2*n+2*l);
        if(c<start)return 0;
        u32 delta=word(m+16+4*n+2*l);
        u32 pos=16+6*n+2*l,range=word(m+pos);
        if(!range)gid=(c+delta)&65535;
        else{
            pos+=range+(c-start)*2;
            if(pos>f->map.size-2)return 0;
            gid=word(m+pos);if(gid)gid=(gid+delta)&65535;
        }
    }else{
        u32 l=0,h=dword(m+12);
        while(l<h){
            u32 mid=l+(h-l)/2;
            const u8 *g=m+16+mid*12;
            if(c<dword(g))h=mid;
            else if(c>dword(g+4))l=mid+1;
            else{
                gid=dword(g+8);
                if(f->format==12)gid+=c-dword(g);
                break;
            }
        }
    }
    return gid<f->count?(int)gid:0;
}
int typeface_width(const Typeface *f,int i){
    if(!f||i<0||i>=f->count||!f->hcount||!f->metrics.p)return 0;
    return word(f->metrics.p+4*min(i,f->hcount-1));
}
static bool simple(FontRange g,u32 n,Outline *o){
    if(!n)return true;
    if(n>(u32)(TT_CONTOURS-o->contours)||g.size<12+n*2)return false;
    int base=o->points,count=0;
    for(u32 i=0;i<n;i++){
        int stop=word(g.p+10+i*2)+1;
        if(stop<=count||stop>TT_POINTS-base)return false;
        o->ends[o->contours++]=base+stop;
        count=stop;
    }
    u32 off=12+n*2+word(g.p+10+n*2);
    if(off>g.size)return false;
    const u8 *p=g.p+off,*end=g.p+g.size;
    OutlinePoint *points=o->p+base;
    for(int i=0;i<count;){
        if(p==end)return false;
        u8 flag=*p++;int run=1;
        if(flag&8){
            if(p==end)return false;
            run+=*p++;
        }
        if(run>count-i)return false;
        while(run--)points[i++].on=flag;
    }
    for(int k=0;k<2;k++){
        int value=0;
        for(int i=0;i<count;i++){
            int flag=points[i].on>>k;
            if(flag&2){
                if(p==end)return false;
                value+=flag&16?(int)*p:-(int)*p;
                p++;
            }else if(!(flag&16)){
                if(end-p<2)return false;
                value+=(i16)word(p);p+=2;
            }
            if(value< -65536||value>65536)return false;
            if(!k)points[i].x=value;
            else{points[i].y=value;points[i].on&=1;}
        }
    }
    o->points+=count;return true;
}
static u32 location(const Typeface *f,int glyph){
    return f->long_offsets?dword(f->locations.p+glyph*4):word(f->locations.p+glyph*2)*2;
}
static float factor(const u8 *p){return ((i16)word(p))/16384.f;}
static bool draw_glyph(const Typeface *f,int i,Outline *o,int depth){
    if(i<0||i>=f->count||depth>=12||--o->budget<0)return false;
    u32 a=location(f,i),b=location(f,i+1);
    if(a==b)return true;
    if(b<a||b-a<10||b>f->shapes.size)return false;
    FontRange glyph=sub(f->shapes,a,b-a);
    int n=(i16)word(glyph.p);
    if(n>=0)return simple(glyph,n,o);
    if(n!=-1)return false;
    int first=o->points,flags;
    const u8 *p=glyph.p+10,*end=glyph.p+glyph.size;
    do{
        if(end-p<6)return false;
        flags=word(p);int subglyph=word(p+2);p+=4;
        int x,y;
        if(flags&1){
            if(end-p<4)return false;
            x=word(p);y=word(p+2);p+=4;
            if(flags&2){x=(i16)x;y=(i16)y;}
        }else{
            x=*p++;y=*p++;
            if(flags&2){x=(int8_t)x;y=(int8_t)y;}
        }
        float xx=1,xy=0,yx=0,yy=1;
        if(flags&8){
            if(end-p<2)return false;
            xx=yy=factor(p);p+=2;
        }else if(flags&64){
            if(end-p<4)return false;
            xx=factor(p);yy=factor(p+2);p+=4;
        }else if(flags&128){
            if(end-p<8)return false;
            xx=factor(p);yx=factor(p+2);xy=factor(p+4);yy=factor(p+6);p+=8;
        }
        int start=o->points;
        if(!draw_glyph(f,subglyph,o,depth+1))return false;
        float dx=x,dy=y;
        if(!(flags&2)){
            if(first+x>=start||start+y>=o->points)return false;
            OutlinePoint v=o->p[first+x],w=o->p[start+y];
            dx=v.x-w.x*xx-w.y*xy;dy=v.y-w.x*yx-w.y*yy;
        }else if(flags&0x800){dx=x*xx+y*xy;dy=x*yx+y*yy;}
        for(int j=start;j<o->points;j++){
            OutlinePoint *q=&o->p[j];
            float a=q->x*xx+q->y*xy+dx,b=q->x*yx+q->y*yy+dy;
            if(a>262144||a< -262144||b>262144||b< -262144)return false;
            q->x=a;q->y=b;
        }
    }while(flags&32);
    return true;
}
bool typeface_outline(const Typeface *f,int i,Outline *o){
    if(!f||!o||!f->locations.p||!f->shapes.p)return false;
    o->budget=128;o->points=o->contours=0;
    if(draw_glyph(f,i,o,0))return true;
    o->points=o->contours=0;return false;
}
