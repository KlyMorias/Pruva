#include "draw.h"
#include "jpeg.h"
typedef struct {
    const u8 *bytes,*alpha;
    int w,h,channels,bits,stride,entries;
    u32 *colors;
    bool indexed,stencil,invert;
    u32 palette[256];
} Image;
static u32 rgb(const u8 *p,int channels){
    if(channels==1)return (u32)p[0]*0x10101;
    if(channels==3)return p[0]*65536u+p[1]*256u+p[2];
    int k=255-p[3];
    return (u32)((255-p[0])*k/255)<<16|((255-p[1])*k/255)<<8|((255-p[2])*k/255);
}
static int components(Token model){
    if(name(model,"DeviceGray")||name(model,"G"))return 1;
    if(name(model,"DeviceRGB")||name(model,"RGB"))return 3;
    if(name(model,"DeviceCMYK")||name(model,"CMYK"))return 4;
    return 0;
}
static bool model(Book *b,Image *image,Token space){
    image->channels=components(space);
    if(image->channels)return true;
    if(space.kind!=PDF_ARRAY)return false;
    Scan s=members(space);
    Token type=pdf_read(b,&s,true);
    if(name(type,"ICCBased")){
        Token profile=pdf_resolve(b,pdf_read(b,&s,true));
        image->channels=pdf_integer(b,profile,"N",0);
        return image->channels==1||image->channels==3||image->channels==4;
    }
    if(name(type,"CalRGB")){image->channels=3;return true;}
    if(name(type,"CalGray")){image->channels=1;return true;}
    if(!name(type,"Indexed"))return false;
    int channels=components(pdf_resolve(b,pdf_read(b,&s,true)));
    int limit=number(pdf_read(b,&s,true),-1);
    if(!channels||limit<0||limit>255)return false;
    Token lookup=pdf_resolve(b,pdf_read(b,&s,true));
    u8 local[1024];const u8 *p=local;
    int n;
    if(is_string(lookup))n=pdf_string(lookup,local,sizeof local);
    else{
        StreamData table=pdf_decode(b,lookup);
        if(!table.p||table.jpeg)return false;
        p=table.p;n=table.n;
    }
    if(n<(limit+1)*channels)return false;
    image->indexed=true;image->entries=limit+1;image->channels=1;
    for(int i=0;i<=limit;i++)image->palette[i]=rgb(p+i*channels,channels);
    return true;
}
static bool read_image(Canvas *c,Image *im,Token object){
    Book *b=c->book;
    int w=pdf_integer(b,object,"Width",0),h=pdf_integer(b,object,"Height",0);
    if(w<1||h<1||w>16384||h>16384||w*h>16777216)return false;
    im->w=w;im->h=h;
    im->stencil=op(pdf_get(b,object,"ImageMask"),"true");
    im->bits=pdf_integer(b,object,"BitsPerComponent",im->stencil?1:8);
    if(im->bits!=8&&im->bits!=1&&im->bits!=2&&im->bits!=4)return false;
    double decode[2];
    im->invert=pdf_numbers(b,pdf_get(b,object,"Decode"),decode,2)&&decode[0]==1&&decode[1]==0;
    StreamData data=pdf_decode(b,object);
    if(!data.p)return false;
    if(data.jpeg){
        JpegInfo info;
        if(w*h>(int)(left(b)/4)||!jpeg_size(data.p,data.n,&info)||info.width!=w||info.height!=h)return false;
        im->colors=space(b,w*h*4);
        if(!im->colors||!jpeg_decode(data.p,data.n,im->colors,w,h,&info))return false;
    }else{
        if(im->stencil)im->channels=1;
        else if(!model(b,im,pdf_get(b,object,"ColorSpace")))return false;
        if(im->channels!=1&&im->bits!=8)return false;
        im->stride=(im->channels*w*im->bits+7)/8;
        if(data.n<(u32)(im->stride*h))return false;
        im->bytes=data.p;
    }
    Token alpha=pdf_get(b,object,"SMask");
    if(alpha.kind==PDF_DICT){
        StreamData a=pdf_decode(b,alpha);
        if(a.p&&!a.jpeg&&pdf_integer(b,alpha,"Width",0)==w&&pdf_integer(b,alpha,"Height",0)==h&&
           pdf_integer(b,alpha,"BitsPerComponent",0)==8&&a.n==(u32)(w*h))im->alpha=a.p;
        else c->result->omitted|=OMIT_EFFECT;
    }
    return true;
}
static u32 sample(const Image *im,int x,int y){
    if(im->colors)return im->colors[y*im->w+x];
    const u8 *r=im->bytes+y*im->stride;
    if(im->channels>1)return rgb(r+x*im->channels,im->channels);
    int bit=x*im->bits;
    int limit=(1<<im->bits)-1;
    int v=(r[bit/8]>>(8-im->bits-(bit&7)))&limit;
    if(im->invert)v=limit-v;
    if(im->indexed)return im->palette[min(im->entries-1,v)];
    return (v*255/limit)*0x10101u;
}
static void raster_image(Canvas *c,Image *im){
    Affine m=c->g.matrix;
    double det=m.a*m.d-m.b*m.c;
    if(det<.000001&&det>-.000001)return;
    double dx=m.e,dy=m.f;
    double x0=dx+dmin(0,m.a)+dmin(0,m.c),x1=dx+dmax(0,m.a)+dmax(0,m.c);
    double y0=dy+dmin(0,m.b)+dmin(0,m.d),y1=dy+dmax(0,m.b)+dmax(0,m.d);
    Bounds q=crop(c->g.area,(Bounds){floor_int(x0),floor_int(y0),ceil_int(x1),ceil_int(y1)});
    if(empty(q)||!spend(c->book,(q.right-q.left)*(q.bottom-q.top)*3))return;
    double a=m.d/det,d=m.a/det,b=-m.b/det,e=-m.c/det;
    bool smooth=im->w<q.right-q.left||im->h<q.bottom-q.top;
    for(int y=q.top;y<q.bottom;y++)for(int x=q.left;x<q.right;x++){
        double u=a*(x+.5-dx)+e*(y+.5-dy),v=1.-(b*(x+.5-dx)+d*(y+.5-dy));
        if(u<0||v<0||u>=1||v>=1)continue;
        double i=bound(u*im->w-(smooth?.5:0.),0,im->w-1);
        double j=bound(v*im->h-(smooth?.5:0.),0,im->h-1);
        int ix=(int)i,iy=(int)j;
        u32 value=sample(im,ix,iy);
        if(smooth){
            int nx=min(ix+1,im->w-1),ny=min(iy+1,im->h-1);
            int fx=(i-ix)*256,fy=(j-iy)*256;
            value=interpolate(interpolate(value,sample(im,nx,iy),fx),
                              interpolate(sample(im,ix,ny),sample(im,nx,ny),fx),fy);
        }
        Ink ink=c->g.fill;
        u32 alpha=im->alpha?im->alpha[iy*im->w+ix]:255;
        if(im->stencil)alpha=alpha*(255-(value&255))/255;
        else ink.rgb=value;
        mark(c,x,y,ink,alpha==255?256:alpha);
    }
}
void draw_image(Canvas *c,Token object){
    u32 mark=c->book->used;
    Image im={0};
    if(read_image(c,&im,object))raster_image(c,&im);
    else c->result->omitted|=OMIT_IMAGE;
    c->book->used=mark;
}
