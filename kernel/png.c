/* Bounded streaming PNG reader. The history and two scanlines are the
 * only buffers whose size depends on the maximum supported dimensions.
 * Neither the full inflated image nor a second IDAT copy is allocated. */
#include "png.h"
#include "inflate.h"
enum { MAX_SIDE=4096, PIXEL_LIMIT=4194304 };
typedef struct {
    int w,h,channels,depth,mode,bpp,stride;
    int count;
    u8 palette[256][4];
    int transparent[3];
    const u8 *source,*end,*next;
    int pos,y,filter,dw,dh,row,out_w,out_h;
    u32 *dest;
    u8 lines[2][MAX_SIDE*4];
} Picture;
static u32 be32(const u8 *p){return ((u32)p[0]<<24)|(p[1]<<16)|(p[2]<<8)|p[3];}
static int be16(const u8 *p){return (p[0]<<8)|p[1];}
static bool parse(Picture *pic,const u8 *b,u32 n){
    if(!png_header(b,n)||n<57||n>4*1024*1024)return false;
    bool trns=false,sealed=false;
    for(u32 i=8,k=0;i<=n-12&&k<2048;k++){
        u32 len=be32(b+i);
        if(len>n-i-12)return false;
        const u8 *type=b+i+4,*body=type+4;
        if(be32(body+len)!=crc32(type,len+4))return false;
        if(!k){
            if(memcmp(type,"IHDR",4)||len!=13||body[10]||body[11]||body[12])return false;
            u32 w=be32(body),h=be32(body+4);
            if(!w||!h||w>MAX_SIDE||h>MAX_SIDE||w*h>PIXEL_LIMIT)return false;
            pic->w=w;pic->h=h;pic->depth=body[8];pic->mode=body[9];
            switch(pic->mode){
                case 0:case 3:pic->channels=1;break;
                case 2:pic->channels=3;break;
                case 4:pic->channels=2;break;
                case 6:pic->channels=4;break;
                default:return false;
            }
            if(pic->depth!=8&&(pic->channels!=1||
               (pic->depth!=4&&pic->depth!=2&&pic->depth!=1)))return false;
            pic->bpp=pic->channels;
            pic->stride=(pic->channels*pic->depth*pic->w+7)/8;
            pic->transparent[0]=-1;
        }else if(!memcmp(type,"IDAT",4)){
            if(sealed||(pic->mode==3&&!pic->count))return false;
            if(!pic->source)pic->source=b+i;
            pic->end=body+len+4;
        }else{
            if(pic->source)sealed=true;
            if(!memcmp(type,"IEND",4))return !len&&i+12==n&&pic->source;
            if(!memcmp(type,"PLTE",4)){
                if(pic->source||pic->count||!len||len>768||len%3||pic->mode==0||pic->mode==4)return false;
                pic->count=len/3;
                if(pic->mode==3&&pic->count>(1<<pic->depth))return false;
                for(int j=0;j<pic->count;j++){
                    memcpy(pic->palette[j],body+3*j,3);
                    pic->palette[j][3]=255;
                }
            }else if(!memcmp(type,"tRNS",4)){
                if(trns||pic->source)return false;
                trns=true;
                if(pic->mode==3){
                    if(!len||(int)len>pic->count)return false;
                    for(u32 j=0;j<len;j++)pic->palette[j][3]=body[j];
                }else if((pic->mode==0&&len==2)||(pic->mode==2&&len==6)){
                    for(u32 j=0;j<len;j+=2)pic->transparent[j/2]=be16(body+j);
                }else return false;
            }else if(!(type[0]&32))return false;
        }
        i+=12+len;
    }
    return false;
}
static int read_data(void *input){
    Picture *p=input;
    for(;;){
        if(p->next&&p->source<p->next)return *p->source++;
        if(p->next)p->source+=4;
        p->next=NULL;
        if(p->source>=p->end)return -1;
        u32 n=be32(p->source);
        p->source+=8;p->next=p->source+n;
    }
}
static int predict(int left,int up,int diagonal){
    int base=left+up-diagonal;
    int a=abs_i(base-left),b=abs_i(base-up),c=abs_i(base-diagonal);
    return a<=b&&a<=c?left:b<=c?up:diagonal;
}
static int sample(const Picture *p,const u8 *line,int x){
    int bit=x*p->depth;
    return (line[bit>>3]>>(8-p->depth-(bit&7)))&((1<<p->depth)-1);
}
static u32 pixel(const Picture *p,const u8 *line,int x){
    int r,g,b,a=255;
    if(p->mode==3){
        const u8 *s=p->palette[sample(p,line,x)];
        r=s[0];g=s[1];b=s[2];a=s[3];
    }else if(p->mode==0){
        int v=sample(p,line,x);
        if(v==p->transparent[0])a=0;
        r=g=b=v*255/((1<<p->depth)-1);
    }else if(p->mode==4){r=g=b=line[2*x];a=line[2*x+1];}
    else{
        const u8 *s=line+x*p->channels;
        r=s[0];g=s[1];b=s[2];
        if(p->mode==6)a=s[3];
        else if(r==p->transparent[0]&&g==p->transparent[1]&&b==p->transparent[2])a=0;
    }
    if(a<255){
        r=(r*a+255*(255-a)+127)/255;
        g=(g*a+255*(255-a)+127)/255;
        b=(b*a+255*(255-a)+127)/255;
    }
    return (r<<16)|(g<<8)|b;
}
static bool finish_row(Picture *p){
    u8 *line=p->lines[p->y&1],*prev=p->lines[(p->y&1)^1];
    if(p->filter)for(int i=0;i<p->stride;i++){
        int l=i>=p->bpp?line[i-p->bpp]:0;
        int d=i>=p->bpp?prev[i-p->bpp]:0,u=prev[i];
        switch(p->filter){
            case 1:line[i]+=l;break;
            case 2:line[i]+=u;break;
            case 3:line[i]+=(l+u)/2;break;
            case 4:line[i]+=predict(l,u,d);break;
            default:return false;
        }
    }
    if(p->mode==3)for(int i=0;i<p->w;i++)if(sample(p,line,i)>=p->count)return false;
    if(p->dest){
        while(p->row<p->dh&&(2*p->row+1)*p->h/(2*p->dh)==p->y){
            u32 *dst=p->dest+(p->row+(p->out_h-p->dh)/2)*p->out_w+(p->out_w-p->dw)/2;
            for(int i=0;i<p->dw;i++)dst[i]=pixel(p,line,(2*i+1)*p->w/(2*p->dw));
            p->row++;
        }
    }
    p->pos=0;p->y++;return true;
}
static bool scan(void *output,const u8 *block,u32 len){
    Picture *p=output;
    while(len){
        if(p->y>=p->h)return false;
        if(!p->pos){p->filter=*block++;p->pos=1;len--;continue;}
        u32 n=min(len,p->stride+1-p->pos);
        memcpy(p->lines[p->y&1]+p->pos-1,block,n);
        len-=n;p->pos+=n;block+=n;
        if(p->pos==p->stride+1&&!finish_row(p))return false;
    }
    return true;
}
static bool read_png(const u8 *data,u32 n,u32 *out,int w,int h,bool fit){
    Picture p={0};
    if(!data||!parse(&p,data,n))return false;
    if(out){
        if(w<=0||h<=0||w>MAX_SIDE||h>MAX_SIDE)return false;
        p.dest=out;p.out_w=w;p.out_h=h;
        p.dw=w;p.dh=h;
        if(fit){if(p.h*w<=p.w*h)p.dh=max(1,w*p.h/p.w);else p.dw=max(1,h*p.w/p.h);}
        if(p.dw!=w||p.dh!=h)for(int i=0;i<w*h;i++)out[i]=0xffffff;
    }
    return zlib_stream(read_data,&p,scan,&p,(p.stride+1)*p.h)&&
           p.y==p.h&&!p.pos&&(!out||p.row==p.dh);
}

bool png_decode(const u8 *data,u32 n,u32 *out,int w,int h){
    return read_png(data,n,out,w,h,true);
}
bool png_size(const u8 *data,u32 n,int *width,int *height){
    if(!png_header(data,n)||n<33||be32(data+8)!=13||memcmp(data+12,"IHDR",4))return false;
    u32 w=be32(data+16),h=be32(data+20);
    if(!w||!h||w>MAX_SIDE||h>MAX_SIDE||w*h>PIXEL_LIMIT)return false;
    *width=w;*height=h;return true;
}
bool png_scaled(const u8 *data,u32 n,u32 *out,int w,int h){
    return out&&read_png(data,n,out,w,h,false);
}
