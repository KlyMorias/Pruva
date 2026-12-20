/* Pruva image reader, ISO/IEC 10918-1 sequential and progressive DCT.
 * Only 8-bit Huffman grayscale, YCbCr and RGB frames are accepted. The
 * frame is decoded into quantized coefficient blocks in a temporary run
 * of pages. Only blocks used by the requested preview are transformed.
 * Never allocate a full RGB copy of a camera image.
 */
#include "jpeg.h"
enum { MAX_AXIS=8192, MAX_SCANS=96, MAX_MARKERS=2048, CACHE_ROWS=2 };
typedef struct {
    const u8 *values;
    u16 begin[17],length[17],index[17];
    u16 quick[256];
} Huff;
typedef struct {i16 v[64];} Coeff;
typedef struct {int y1;u8 sample[64];} Tile;
typedef struct {
    int id,sx,sy,tx,ty,nx,ny,columns,rows,quantizer;
    int dc,ac,predict;
    i8 plane[64];
    u8 quant[64];
    Coeff *blocks;
    Tile *tiles;
} Plane;
typedef struct {
    const u8 *p,*end;
    u32 reservoir;
    int bits;
    bool error;
} Reader;
typedef struct {
    Reader s;
    int width,height,channels,mx,my,columns,rows;
    Plane planes[3];
    Huff dc[4],ac[4];
    u8 q[4][64];
    bool progressive,rgb,render;
    int restart,order[3],start,last,high,low,run,scans;
    int orientation;
    u64 work;
    void *storage;
} Jpeg;
static const u8 zigzag[]={
    0, 1, 8,16, 9, 2, 3,10,17,24,32,25,18,11, 4, 5,
   12,19,26,33,40,48,41,34,27,20,13, 6, 7,14,21,28,
   35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,
   58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63
};
static int be(const u8 *p){return (p[0]<<8)|p[1];}
static int word(const u8 *p,bool little){
    return little?p[0]|(p[1]<<8):be(p);
}
static u32 dword(const u8 *p,bool le){
    return le?word(p,true)|((u32)word(p+2,true)<<16):((u32)be(p)<<16)|be(p+2);
}
static void exif(Jpeg *j,const u8 *p,int length){
    if(length<20||memcmp(p,"Exif\0\0",6))return;
    p+=6;
    u32 n=length-6;
    bool little=*p=='I';
    if((!little&&*p!='M')||p[0]!=p[1]||word(p+2,little)!=42)return;
    u32 k=dword(p+4,little);
    if(k<8||k>n-2)return;
    int fields=word(p+k,little);k+=2;
    for(int i=0;i<fields&&k+12<=n;i++,k+=12){
        if(word(p+k,little)!=274||word(p+k+2,little)!=3||dword(p+k+4,little)!=1)continue;
        int v=word(p+k+8,little);
        if(v>=1&&v<=8)j->orientation=v;
        return;
    }
}
static bool quantizers(Jpeg *j,const u8 *p,int n){
    if(!n||n%65)return false;
    while(n){
        int k=*p++;
        if(k>=4)return false; /* 8-bit quantization only */
        for(int i=0;i<64;i++){
            u8 v=*p++;
            if(!v)return false;
            j->q[k][zigzag[i]]=v;
        }
        n-=65;
    }
    return true;
}
static bool huffman(Jpeg *j,const u8 *p,int n){
    if(!n)return false;
    while(n>0){
        if(n<17)return false;
        int id=*p++;
        if(id&~0x13)return false;
        Huff *t=(id&16?j->ac:j->dc)+(id&3);
        memset(t,0,sizeof *t);
        int code=0,total=0;
        for(int i=1;i<=16;i++){
            int count=*p++;
            if(code+count>=(1<<i)||total+count>256)return false; /* reserve all-ones */
            t->begin[i]=code;t->length[i]=count;t->index[i]=total;
            code=(code+count)*2;total+=count;
        }
        if(!total||total>n-17)return false;
        t->values=p;
        for(int i=1;i<=8;i++)for(int k=0;k<t->length[i];k++){
            int pos=(t->begin[i]+k)<<(8-i),end=pos+(1<<(8-i));
            u16 packed=(i<<8)|p[t->index[i]+k];
            while(pos<end)t->quick[pos++]=packed;
        }
        p+=total;n-=17+total;
    }
    return true;
}
/* Never pass a marker while looking ahead. 0xff00 represents a single
 * data byte. A marker cannot be used to complete a partial code. */
static inline bool more(Reader *s){
    if(s->p>=s->end)return false;
    u8 ch=*s->p;
    if(ch==255){
        if(s->end-s->p<2||s->p[1])return false;
        s->p++;
    }
    s->p++;s->reservoir=(s->reservoir<<8)|ch;s->bits+=8;return true;
}
static inline int bits(Reader *s,int count){
    while(s->bits<count)if(!more(s)){s->error=true;return 0;}
    s->bits-=count;
    return (s->reservoir>>s->bits)&((1u<<count)-1);
}
static inline int hcode(Reader *s,const Huff *t){
    if((s->bits>=8||more(s))&&s->bits>=8){
        u16 packed=t->quick[(s->reservoir>>(s->bits-8))&255];
        if(packed){s->bits-=packed>>8;return packed&255;}
    }
    int code=0;
    for(int i=1;i<=16;i++){
        code=(code<<1)|bits(s,1);
        int k=code-t->begin[i];
        if(k>=0&&k<t->length[i])return t->values[t->index[i]+k];
    }
    s->error=true;return 0;
}
static inline int magnitude(Reader *s,int n){
    if(!n)return 0;
    int raw=bits(s,n);
    return raw<(1<<(n-1))?raw-((1<<n)-1):raw;
}
static int marker(Reader *s){
    if(s->p>=s->end||*s->p!=255)return -1;
    do s->p++;while(s->p<s->end&&*s->p==255);
    return s->p<s->end?*s->p++:-1;
}
static bool frame(Jpeg *j,const u8 *p,int n,int type){
    if(j->channels||n<9||p[0]!=8)return false;
    j->width=be(p+3);j->height=be(p+1);j->channels=p[5];j->progressive=type==194;
    if(!j->width||!j->height||j->width>MAX_AXIS||j->height>MAX_AXIS||
       j->width*j->height>JPEG_PIXELS||(j->channels!=1&&j->channels!=3)||n!=6+j->channels*3)return false;
    int total=0;
    for(int i=0;i<j->channels;i++){
        Plane *ch=&j->planes[i];
        ch->id=p[6+i*3];ch->quantizer=p[8+i*3];
        for(int k=0;k<i;k++)if(ch->id==j->planes[k].id)return false;
        int ratio=p[7+i*3];ch->sx=ratio>>4;ch->sy=ratio&15;
        if(!ch->sx||!ch->sy||ch->sx>4||ch->sy>4||ch->quantizer>=4)return false;
        if(j->channels==1)ch->sx=ch->sy=1;
        total+=ch->sx*ch->sy;
        j->mx=max(j->mx,ch->sx);j->my=max(j->my,ch->sy);
        memset(ch->plane,-1,sizeof ch->plane);
    }
    if(total>10)return false;
    if(j->channels==3&&p[6]=='R'&&p[9]=='G'&&p[12]=='B')j->rgb=true;
    j->columns=(j->width+8*j->mx-1)/(8*j->mx);
    j->rows=(j->height+8*j->my-1)/(8*j->my);
    for(int i=0;i<j->channels;i++){
        Plane *ch=j->planes+i;
        if(j->mx%ch->sx||j->my%ch->sy)return false;
        ch->tx=j->mx/ch->sx;ch->ty=j->my/ch->sy;
        ch->nx=(j->width+ch->tx-1)/ch->tx;ch->ny=(j->height+ch->ty-1)/ch->ty;
        ch->columns=j->columns*ch->sx;ch->rows=j->rows*ch->sy;
    }
    return true;
}
static bool buffers(Jpeg *j){
    if(j->storage||(!j->render&&!j->progressive))return true;
    size_t size=0;
    for(int i=0;i<j->channels;i++){
        Plane *ch=j->planes+i;
        size+=sizeof(Coeff)*ch->columns*ch->rows;
        if(j->render)size+=sizeof(Tile)*ch->columns*CACHE_ROWS;
    }
    if(!size||size>104ul*1024*1024)return false;
    u8 *p=page_acquire(size);
    if(!p)return false;
    j->storage=p;
    for(int i=0;i<j->channels;i++){
        Plane *ch=j->planes+i;
        ch->blocks=(Coeff*)p;p+=sizeof(Coeff)*ch->columns*ch->rows;
        if(j->render){ch->tiles=(Tile*)p;p+=sizeof(Tile)*ch->columns*CACHE_ROWS;}
    }
    return true;
}
static bool put(i16 *coefficient,int value,int scale){
    int v=value*(1<<scale);
    if(v< -32767||v>32767)return false;
    *coefficient=(i16)v;return true;
}
static bool first_ac(Jpeg *j,Plane *ch,Coeff *block,int k){
    Reader *s=&j->s;
    if(j->run){j->run--;return true;}
    while(k<=j->last){
        int token=hcode(s,j->ac+ch->ac);
        int skip=token>>4,n=token&15;
        if(n){
            k+=skip;
            if(k>j->last||n>10||!put(block->v+zigzag[k],magnitude(s,n),j->low))return false;
            k++;
        }else if(skip==15){
            k+=16;
            if(k>j->last+1)return false;
        }else{
            if(skip&&!j->progressive)return false;
            j->run=(1<<skip)+bits(s,skip)-1;
            break;
        }
        if(s->error)return false;
    }
    return !s->error;
}
static bool refine(Reader *s,i16 *q,int bit){
    if(bits(s,1)&&!(abs_i(*q)&bit)){
        int n=*q+(*q<0?-bit:bit);
        if(n< -32767||n>32767)return false;
        *q=n;
    }
    return !s->error;
}
/* In progressive refinement a zero-run counts only the coefficients
 * still zero in the previous scan. Every nonzero coefficient crossed
 * consumes one refinement bit, including inside an end-of-band run. */
static bool later_ac(Jpeg *j,Plane *ch,Coeff *block){
    Reader *s=&j->s;
    int k=j->start,bit=1<<j->low;
    while(!j->run&&k<=j->last){
        int token=hcode(s,j->ac+ch->ac),skip=token>>4;
        int size=token&15,new_value=0;
        if(size==1)new_value=bits(s,1)?bit:-bit;
        else if(size)return false;
        else if(skip<15){j->run=(1<<skip)+bits(s,skip);break;}
        else skip=16;
        if(s->error)return false;
        while(k<=j->last){
            i16 *v=block->v+zigzag[k];
            if(*v){if(!refine(s,v,bit))return false;}
            else if(skip)skip--;
            else break;
            k++;
            if(!new_value&&!skip)break;
        }
        if(skip)return false;
        if(new_value){
            if(k>j->last||block->v[zigzag[k]])return false;
            block->v[zigzag[k++]]=new_value;
        }
    }
    if(j->run){
        while(k<=j->last){
            i16 *v=block->v+zigzag[k++];
            if(*v&&!refine(s,v,bit))return false;
        }
        j->run--;
    }
    return !s->error;
}
static bool one_block(Jpeg *j,Plane *ch,Coeff *block){
    Reader *s=&j->s;
    if(!j->start){
        if(!j->high){
            int size=hcode(s,j->dc+ch->dc);
            if(size>11||s->error)return false;
            ch->predict+=magnitude(s,size);
            if(!put(block->v,ch->predict,j->low))return false;
        }else if(bits(s,1)){
            block->v[0]=(i16)((u16)block->v[0]|(1u<<j->low));
        }
        if(!j->last||s->error)return !s->error;
    }
    if(j->high)return later_ac(j,ch,block);
    return first_ac(j,ch,block,max(j->start,1));
}
static bool scan(Jpeg *j,const u8 *p,int n){
    Reader *s=&j->s;
    if(!n||!p[0]||p[0]>j->channels||n!=4+2*p[0]||++j->scans>MAX_SCANS)return false;
    int count=p[0];
    j->start=p[n-3];j->last=p[n-2];j->high=p[n-1]>>4;j->low=p[n-1]&15;
    if(j->progressive){
        if(j->start>j->last||j->last>63||j->high>13||j->low>13||
           (j->high&&j->high!=j->low+1)||(!j->start&&j->last)||(j->start&&count!=1))return false;
    }else if(j->start||j->last!=63||j->high||j->low)return false;
    int nr=j->rows,nc=j->columns;u64 multiplicity=0;
    for(int i=0;i<count;i++){
        int c=0;
        while(c<j->channels&&j->planes[c].id!=p[1+2*i])c++;
        if(c==j->channels)return false;
        for(int k=0;k<i;k++)if(j->order[k]==c)return false;
        j->order[i]=c;
        Plane *ch=j->planes+c;
        int t=p[2+2*i];ch->dc=t>>4;ch->ac=t&15;
        if(ch->dc>3||ch->ac>3||!j->q[ch->quantizer][0]||
           (!j->start&&!j->high&&!j->dc[ch->dc].values)||
           (j->last&&!j->ac[ch->ac].values)||(j->start&&ch->plane[0]<0))return false;
        if(ch->plane[0]<0)memcpy(ch->quant,j->q[ch->quantizer],sizeof ch->quant);
        for(int k=j->start;k<=j->last;k++){
            if(ch->plane[k]!=(j->high?j->high:-1))return false;
            ch->plane[k]=j->low;
        }
        ch->predict=0;
        if(count==1){nr=(ch->ny+7)/8;nc=(ch->nx+7)/8;multiplicity=1;}
        else multiplicity+=ch->sx*ch->sy;
    }
    /* A progressive, nearly constant frame can have a tiny file size but
     * demand many scans over the same megapixels. Bound both dimensions. */
    j->work+=multiplicity*nr*nc*(1+j->last-j->start);
    if(j->work>360000000ull||!buffers(j))return false;
    int mcu=0,rst=0;
    j->run=0;s->bits=0;
    Coeff discard={0};
    for(int row=0;row<nr;row++)for(int col=0;col<nc;col++){
        if(j->restart&&mcu==j->restart){
            if(j->run||s->bits>7||marker(s)!=208+(rst&7))return false;
            s->bits=0;mcu=0;rst++;
            for(int i=0;i<count;i++)j->planes[j->order[i]].predict=0;
        }
        for(int i=0;i<count;i++){
            Plane *ch=&j->planes[j->order[i]];
            int sy=count==1?1:ch->sy,sx=count==1?1:ch->sx;
            for(int y=0;y<sy;y++)for(int x=0;x<sx;x++){
                int idx=(row*sy+y)*ch->columns+col*sx+x;
                if(idx>=ch->columns*ch->rows)return false;
                Coeff *block=ch->blocks?ch->blocks+idx:&discard;
                if(!one_block(j,ch,block))return false;
            }
        }
        mcu++;
    }
    return !j->run&&!s->error&&s->bits<=7;
}
static bool parse(Jpeg *j,bool dimensions){
    Reader *s=&j->s;
    for(int i=0;i<MAX_MARKERS;i++){
        int type=marker(s);
        if(type==217){
            if(!j->scans)return false;
            for(int k=0;k<j->channels;k++)if(j->planes[k].plane[0]<0)return false;
            return true;
        }
        if(type<0||s->end-s->p<2)return false;
        int len=be(s->p)-2;
        s->p+=2;
        if(len<0||len>s->end-s->p)return false;
        const u8 *p=s->p;s->p+=len;
        switch(type){
            case 192:case 193:case 194:if(!frame(j,p,len,type))return false;break;
            case 196:if(!huffman(j,p,len))return false;break;
            case 218:if(dimensions)return j->channels>0;
                if(!scan(j,p,len))return false;
                break;
            case 219:if(!quantizers(j,p,len))return false;break;
            case 221:if(len!=2)return false;j->restart=be(p);break;
            case 225:exif(j,p,len);break;
            case 238:if(len>=12&&!memcmp(p,"Adobe",5))j->rgb=p[11]==0;break;
            case 254:break;
            default:if(type<224||type>239)return false;
        }
    }
    return false;
}
/* Orthonormal 8x8 DCT basis, Q12. Use the mirror symmetry of columns.
 * The first pass keeps two fractional bits. Intermediate sums need
 * more than 32 bits for legal table values and malformed coefficients. */
static const i16 basis[4][8]={
    {1448,2009,1892,1703,1448,1138,784,400},
    {1448,1703,784,-400,-1448,-2009,-1892,-1138},
    {1448,1138,-784,-2009,-1448,400,1892,1703},
    {1448,400,-1892,-1138,1448,1703,-784,-2009},
};
static inline void idct_line(const int *in,int stride,int *out,int drop){
    i64 bias=1ll<<(drop-1);
    if(!(in[stride]|in[2*stride]|in[3*stride]|in[4*stride]|in[5*stride]|in[6*stride]|in[7*stride])){
        int q=(in[0]*(i64)basis[0][0]+bias)>>drop;
        for(int i=0;i<8;i++)out[i]=q;
        return;
    }
    for(int k=0;k<4;k++){
        const i16 *m=basis[k];
        i64 even=bias,odd=0;
        for(int t=0;t<8;t+=2){
            even+=(i64)m[t]*in[t*stride];
            odd+=(i64)m[t+1]*in[(t+1)*stride];
        }
        out[k]=(even+odd)>>drop;out[7-k]=(even-odd)>>drop;
    }
}
static void inverse(Plane *plane,Tile *tile,int bx,int by){
    const i16 *q=plane->blocks[by*plane->columns+bx].v;
    int row[8],tmp[64],ac=0;
    for(int i=1;i<64;i++)ac|=q[i];
    if(!ac){
        int v=((q[0]*(int)plane->quant[0]+4)>>3)+128;
        memset(tile->sample,clamp(v,0,255),64);return;
    }
    for(int y=0;y<8;y++){
        for(int i=0;i<8;i++)row[i]=q[y*8+i]*(int)plane->quant[y*8+i];
        idct_line(row,1,tmp+y*8,10);
    }
    for(int x=0;x<8;x++){
        idct_line(tmp+x,8,row,14);
        for(int y=0;y<8;y++)tile->sample[y*8+x]=clamp(row[y]+128,0,255);
    }
}
static inline int sample(Plane *p,int x,int y){
    int bx=x>>3,by=y>>3;
    Tile *tile=p->tiles+(by%CACHE_ROWS)*p->columns+bx;
    if(tile->y1!=by+1){
        inverse(p,tile,bx,by);
        tile->y1=by+1;
    }
    return tile->sample[(y&7)*8+(x&7)];
}
static int channel(Plane *p,int u,int v){
    int px=clamp(u/p->tx-128,0,(p->nx-1)<<8),py=clamp(v/p->ty-128,0,(p->ny-1)<<8);
    int x=px>>8,y=py>>8,fx=px&255,fy=py&255;
    int a=sample(p,x,y);
    if(!fx&&!fy)return a;
    int top=(256-fx)*a+(fx?fx*sample(p,x+1,y):0);
    if(!fy)return (top+128)>>8;
    int lower=(256-fx)*sample(p,x,y+1)+(fx?fx*sample(p,x+1,y+1):0);
    return (top*(256-fy)+lower*fy+32768)>>16;
}
static u32 pixel(Jpeg *j,int u,int v){
    int y=channel(j->planes,u,v);
    if(j->channels==1)return 0x010101u*y;
    int cb=channel(j->planes+1,u,v),cr=channel(j->planes+2,u,v);
    if(j->rgb)return (y<<16)|(cb<<8)|cr;
    cb-=128;cr-=128;
    int r=y+((91881*cr+32768)>>16);
    int g=y+((-22554*cb-46802*cr+32768)>>16);
    int b=y+((116130*cb+32768)>>16);
    return (clamp(r,0,255)<<16)|(clamp(g,0,255)<<8)|clamp(b,0,255);
}
static void render(Jpeg *j,u32 *out,int width,int height,bool fit){
    int o=j->orientation;
    bool swap=o>=5;
    int w=swap?height:width,h=swap?width:height;
    int dx=w,dy=h;
    if(fit){
        if(w*j->height<=h*j->width)dy=max(1,w*j->height/j->width);
        else dx=max(1,h*j->width/j->height);
    }
    if(dx<w||dy<h)for(int k=0;k<width*height;k++)out[k]=0xffffff;
    bool flip_x=o==2||o==3||o==7||o==8,flip_y=o==3||o==4||o==6||o==7;
    /* Walk in unrotated order to preserve the two-row tile cache. */
    for(int y=0;y<dy;y++){
        int v=(int)((2ll*y+1)*j->height*128/dy);
        int t=(h-dy)/2+(flip_y?dy-y-1:y);
        for(int x=0;x<dx;x++){
            int u=(int)((2ll*x+1)*j->width*128/dx);
            int s=(w-dx)/2+(flip_x?dx-x-1:x);
            out[swap?s*width+t:t*width+s]=pixel(j,u,v);
        }
    }
}
static bool read_jpeg(const u8 *data,u32 n,u32 *out,int w,int h,JpegInfo *info,bool dims,bool fit){
    if(!jpeg_header(data,n)||n>JPEG_BYTES)return false;
    if(out&&(w<1||h<1||w>4096||h>4096))return false;
    Jpeg j={.s={.p=data+2,.end=data+n},.orientation=1,.render=out!=NULL};
    bool ok=parse(&j,dims);
    if(ok&&out)render(&j,out,w,h,fit);
    if(j.storage)page_release(j.storage);
    if(ok&&info){
        bool swap=j.orientation>=5;
        *info=(JpegInfo){swap?j.height:j.width,swap?j.width:j.height,j.orientation,j.progressive};
    }
    return ok;
}

bool jpeg_decode(const u8 *data,u32 n,u32 *out,int w,int h,JpegInfo *info){
    return read_jpeg(data,n,out,w,h,info,false,true);
}
bool jpeg_size(const u8 *data,u32 n,JpegInfo *info){
    return info&&read_jpeg(data,n,NULL,0,0,info,true,false);
}
bool jpeg_scaled(const u8 *data,u32 n,u32 *out,int w,int h){
    return out&&read_jpeg(data,n,out,w,h,NULL,false,false);
}
