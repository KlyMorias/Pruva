/* The drawing history contains immutable, size-aware snapshots. Only the
 * active frame can change. Undo, redo and eviction transfer ownership,
 * without touching any PruvaFS file or referencing a gallery cache. */
#include "canvas.h"
#include "inflate.h"

static u32 size_of(const Plane *p){return align_up((u64)p->w*p->h*4,4096);}
static void remove_at(Canvas *c,int index){
    Plane *p=c->frames+index;
    c->bytes-=size_of(p);
    page_release(p->data);
    memmove(p,p+1,(--c->count-index)*sizeof *p);
    c->frames[c->count]=(Plane){0};
    if(c->index>=index&&c->index)c->index--;
}
void canvas_close(Canvas *c){
    while(c->count)remove_at(c,c->count-1);
    *c=(Canvas){0};
}
bool canvas_begin(Canvas *c,int w,int h,Color *image){
    if(!canvas_fits(w,h))return false;
    Plane first={image,w,h};
    if(!image){
        first.data=page_acquire(w*h*4);
        if(!first.data)return false;
        for(int i=0;i<w*h;i++)first.data[i]=0xffffff;
    }
    canvas_close(c);
    c->frames[0]=first;c->count=1;c->bytes=size_of(&first);
    return true;
}
bool canvas_step(Canvas *c,int direction){
    if(direction!=1&&direction!=-1)return false;
    if(c->index+direction<0||c->index+direction>=c->count)return false;
    c->index+=direction;return true;
}
static Plane *push(Canvas *c,int w,int h){
    if(!c->count||!canvas_fits(w,h))return NULL;
    Plane fresh={NULL,w,h};
    u32 bytes=size_of(&fresh);
    while(c->count>c->index+1)remove_at(c,c->count-1);
    while(c->index>0&&(c->bytes+bytes>CANVAS_RAM||c->count>=CANVAS_STEPS||page_largest()<bytes))
        remove_at(c,0);
    fresh.data=page_acquire(bytes);
    if(!fresh.data)return NULL;
    c->frames[++c->index]=fresh;c->count++;c->bytes+=bytes;
    return canvas_now(c);
}
bool canvas_copy(Canvas *c){
    Plane old=*canvas_now(c);
    Plane *p=push(c,old.w,old.h);
    if(!p)return false;
    memcpy(p->data,old.data,p->w*p->h*4);return true;
}
bool canvas_crop(Canvas *c,Rect r){
    Plane old=*canvas_now(c);
    if(r.w<=0||r.h<=0||r.x<0||r.y<0||r.x>old.w-r.w||r.y>old.h-r.h)return false;
    Plane *q=push(c,r.w,r.h);
    if(!q)return false;
    for(int y=0;y<r.h;y++)memcpy(q->data+y*r.w,old.data+(r.y+y)*old.w+r.x,r.w*4);
    return true;
}
bool canvas_rotate(Canvas *c,bool mirror){
    Plane old=*canvas_now(c);
    Plane *p=push(c,mirror?old.w:old.h,mirror?old.h:old.w);
    if(!p)return false;
    for(int y=0;y<old.h;y++)for(int x=0;x<old.w;x++){
        int index=mirror?y*old.w+old.w-1-x:x*old.h+old.h-1-y;
        p->data[index]=old.data[y*old.w+x];
    }
    return true;
}
void canvas_blocks(Plane *p,Rect r,int size){
    if(size<1||size>128||r.w<=0||r.h<=0||r.x<0||r.y<0||r.x>p->w-r.w||r.y>p->h-r.h)return;
    for(int y=r.y;y<bottom(r);y+=size)for(int x=r.x;x<right(r);x+=size){
        int x2=min(right(r),x+size),y2=min(bottom(r),y+size);
        u32 red=0,green=0,blue=0,n=(x2-x)*(y2-y);
        for(int i=y;i<y2;i++)for(int j=x;j<x2;j++){
            u32 c=p->data[i*p->w+j];red+=(c>>16)&255;green+=(c>>8)&255;blue+=c&255;
        }
        u32 avg=(red/n<<16)|(green/n<<8)|blue/n;
        for(int i=y;i<y2;i++)for(int j=x;j<x2;j++)p->data[i*p->w+j]=avg;
    }
}
static void offer(Plane *p,int i,Color from,Color to,int *queue,int *end){
    if(p->data[i]!=from)return;
    p->data[i]=to;queue[(*end)++]=i;
}
bool canvas_fill(Canvas *c,int x,int y,Color color){
    Plane *p=canvas_now(c);
    if(x<0||x>=p->w||y<0||y>=p->h)return false;
    int w=p->w,n=w*p->h,start=y*w+x;
    Color old=p->data[start];
    if(old==color)return true;
    int *queue=page_acquire(n*sizeof *queue);
    if(!queue)return false;
    if(!canvas_copy(c)){page_release(queue);return false;}
    p=canvas_now(c);
    int end=0;
    offer(p,start,old,color,queue,&end);
    for(int k=0;k<end;k++){
        int i=queue[k];
        if(i>=w)offer(p,i-w,old,color,queue,&end);
        if(i+w<n)offer(p,i+w,old,color,queue,&end);
        if(i%w)offer(p,i-1,old,color,queue,&end);
        if(i%w!=w-1)offer(p,i+1,old,color,queue,&end);
    }
    page_release(queue);
    return true;
}
u32 canvas_bmp(const Plane *p,u8 *out,u32 capacity){
    if(!p||!p->data||!out||!canvas_fits(p->w,p->h))return 0;
    Bitmap header=bitmap_header(p->w,p->h);
    if(header.size>capacity)return 0;
    memcpy(out,&header,sizeof header);
    int stride=align_up(p->w*3,4);
    for(int y=0;y<p->h;y++){
        u8 *q=out+54+stride*(p->h-y-1);
        for(int x=0;x<p->w;x++){
            Color c=p->data[p->w*y+x];*q++=c;*q++=c>>8;*q++=c>>16;
        }
        memset(q,0,stride-p->w*3);
    }
    return header.size;
}

/* RGB PNG with a single bounded IDAT. The old unfiltered row is separate
 * from the zlib input so even identical rows predict correctly. */
static void big32(u8 *d,u32 n){
    d[0]=n>>24;d[1]=n>>16;d[2]=n>>8;d[3]=n;
}
static u8 *chunk(u8 *p,const char *type,u32 n){
    big32(p,n);memcpy(p+4,type,4);big32(p+8+n,crc32(p+4,4+n));return p+12+n;
}
static int paeth(int a,int b,int c){
    int x=abs_i(b-c),y=abs_i(a-c),z=abs_i(a+b-c-c);
    return x<=y&&x<=z?a:y<=z?b:c;
}
static u8 predict(int mode,int a,int b,int c){
    if(mode==1)return a;
    if(mode==2)return b;
    if(mode==3)return (a+b)>>1;
    if(mode==4)return paeth(a,b,c);
    return 0;
}
static void filter_row(u8 *dst,const u8 *p,const u8 *old,int n){
    u32 cost[5]={0};
    for(int i=0;i<n;i++){
        int a=i>=3?p[i-3]:0,b=old[i],c=i>=3?old[i-3]:0;
        for(int k=0;k<5;k++)cost[k]+=abs_i((i8)(p[i]-predict(k,a,b,c)));
    }
    int best=0;
    for(int k=1;k<5;k++)if(cost[k]<cost[best])best=k;
    *dst++=best;
    for(int i=0;i<n;i++)
        dst[i]=p[i]-predict(best,i>=3?p[i-3]:0,old[i],i>=3?old[i-3]:0);
}
u32 canvas_png(const Plane *p,u8 *out,u32 capacity){
    if(!p||!p->data||!out||!canvas_fits(p->w,p->h)||capacity<=57)return 0;
    const int stride=p->w*3,bytes=(stride+1)*p->h;
    u8 *rows=page_acquire(bytes+stride*2);
    if(!rows)return 0;
    u8 *prev=rows+bytes,*row=prev+stride;
    memset(prev,0,stride);
    for(int y=0;y<p->h;y++){
        for(int x=0;x<p->w;x++){
            Color c=p->data[y*p->w+x];
            row[3*x]=c>>16;row[3*x+1]=c>>8;row[3*x+2]=c;
        }
        filter_row(rows+y*(stride+1),row,prev,stride);
        u8 *swap=prev;prev=row;row=swap;
    }
    u32 size=zlib_pack(rows,bytes,out+41,capacity-57);
    page_release(rows);
    if(!size)return 0;
    memcpy(out,"\x89PNG\r\n\x1a\n",8);
    big32(out+16,p->w);big32(out+20,p->h);
    memcpy(out+24,"\x08\x02\0\0\0",5);
    u8 *idat=chunk(out+8,"IHDR",13);
    chunk(chunk(idat,"IDAT",size),"IEND",0);
    return 57+size;
}
