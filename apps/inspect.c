/* Read-only inspector for arbitrary binary files. The preview never
 * executes data, invokes a codec or keeps a borrowed filesystem buffer. */
#include "apps.h"
#include "filehash.h"
enum { BACK=800,EXPORT,VERIFY,PREV,NEXT,JUMP,DIGEST,SCRUB };
static int file=-1,cols=16,rows=10;
static u32 offset_,version;
static FileHash check;
static char signature[65];
static bool busy;
static u64 refresh;
static u32 end_offset(void){
    if(file<0||!node(file)||!node(file)->len)return 0;
    return max(0,((int)node(file)->len-1)/cols-(rows-1))*cols;
}
static void scroll_to(int pos){
    offset_=clamp(pos,0,end_offset())/cols*cols;dirty=true;
}
bool inspect_active(void){
    if(file<0)return false;
    if(node(file)&&file_revision[file]==version&&!fs_child(FS_TRASH,file))return true;
    file=-1;busy=false;dirty=true;return false;
}
void inspect_open(int id){
    file=-1;busy=false;dirty=true;
    if(!node(id)||id<FS_FIRST||folder(id)||fs_child(FS_TRASH,id))return;
    version=file_revision[id];file=id;
    offset_=0;*signature=0;check=(FileHash){0};
    logf_("Inspect: id=%d size=%u\n",id,node(id)->len);
}
static bool jump_to(int id,const char *s){
    int base=10;u64 off=0;
    if(s[0]=='0'&&(s[1]=='x'||s[1]=='X')){base=16;s+=2;}
    if(file!=id||!*s||!inspect_active())goto invalid;
    while(*s){
        int c=lower_ch((u8)*s++);
        int d=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:16;
        if(d>=base)goto invalid;
        off=off*base+d;
        if(off>=node(file)->len)goto invalid;
    }
    scroll_to(off);return true;
invalid:
    modal_error("Dosya içinde geçerli bir bayt konumu gir.");return false;
}
void inspect_tick(void){
    if(!inspect_active()||!busy)return;
    u64 start=millis();
    for(int i=0;i<12;i++){
        filehash_step(&check);
        if(check.complete||check.error){
            if(check.complete){
                digest_text(check.digest,signature);
                logf_("Inspect: SHA256 %s\n",signature);
            }
            busy=false;dirty=true;return;
        }
        if(millis()-start>=9)break;
    }
    if(now>=refresh){refresh=now+82;dirty=true;}
}
void inspect_draw(Rect r){
    const Node *n=node(file);
    Rect inner=inset(r,18);
    int x=inner.x,y=inner.y,w=inner.w,end=right(inner);
    tool(box(x,y,34,34),BACK,0,S_LEFT,"Klasöre dön · Esc",false);
    trunc_text(x+47,y+7,w-376,B16,th.ink,n->name);
    char line[100];
    FMT(line,"%u bayt   ·   Salt okunur",n->len);
    text(x+47,y+28,M13,th.subtle,line);
    tool(box(end-319,y,36,36),JUMP,0,S_SEARCH,"Konuma git · Ctrl + G",false);
    btn(box(end-277,y,127,36),VERIFY,0,busy?"İptal":"SHA-256",busy?S_CLOSE:S_CHECK,false,false);
    btn(box(end-141,y,141,36),EXPORT,0,"Dışa aktar",S_ARROW,false,false);
    y+=57;
    int unit=tw(CODE14,"0");
    cols=w>=86+unit*67?16:8;
    rows=max(1,(bottom(inner)-y-96)/22);
    int width=unit*(cols*4+12);
    int start=x+max(10,(w-width)/2),hy=start+unit*11,asc=hy+unit*(cols*3+1);
    offset_=min(offset_,end_offset())/cols*cols;
    Rect surface=box(x,y,w,rows*22+39);
    card(surface,8);
    text(start,y+16,B12,th.subtle,"KONUM");
    for(int i=0;i<cols;i++){FMT(line,"%02X",i);text(hy+i*3*unit,y+16,CODE14,th.subtle,line);}
    text(asc,y+16,B12,th.subtle,"ASCII");
    fill(box(x+1,y+31,w-2,1),th.line,255);
    for(int j=0;j<rows;j++){
        u32 at=offset_+j*cols;
        if(at>=n->len)break;
        int c=min(n->len-at,cols),py=y+45+j*22;
        if(j&1)fill(box(x+2,py-11,w-14,22),th.sidebar,128);
        FMT(line,"%08X",at);text(start,py,CODE14,th.subtle,line);
        u8 block[16];
        if(!fs_read_at(file,at,block,c)){
            text(hy,py,M13,th.bad,"Veri okunamadı veya bozuk.");break;
        }
        char ascii[17];
        for(int i=0;i<c;i++){
            int v=block[i];
            FMT(line,"%02X",v);
            text(hy+i*3*unit,py,CODE14,v?th.ink:th.faint,line);
            ascii[i]=v>=32&&v<127?v:'.';
        }
        ascii[c]=0;text(asc,py,CODE14,th.subtle,ascii);
    }
    if(end_offset()){
        Rect track=box(end-11,y+36,8,rows*22);
        int high=max(18,(int)((u64)track.h*rows*cols/n->len));
        int z=(u64)offset_*(track.h-high)/end_offset();
        rounded(box(track.x+1,track.y+z,5,high),2,th.faint,171);
        hit(track,SCRUB,high);
    }
    int by=bottom(surface)+26;
    if(busy){
        FMT(line,"Doğrulanıyor     %u / %u KiB",check.position>>10,check.total>>10);
        text(x+3,by,M14,th.ink,line);
    }else if(check.error)text(x+3,by,M14,th.bad,"Dosya okunamadı veya bütünlük kontrolü başarısız oldu.");
    else if(*signature){
        int reserve=w>=unit*64+166?94:0;
        int len=w-reserve-90>=unit*64?64:32;
        if(reserve)text(x+3,by,B13,th.subtle,"SHA-256");
        memcpy(line,signature,len);line[len]=0;
        text(x+reserve,by-(len==32?8:0),CODE14,th.ink,line);
        if(len==32)text(x+reserve,by+10,CODE14,th.ink,signature+32);
        tool(box(end-119,by-17,34,34),DIGEST,0,S_COPY,"Özeti kopyala · Ctrl + C",false);
    }else text(x+2,by,M13,th.subtle,"F5   Bütünlüğü denetle       Ctrl + G   Konuma git");
    tool(box(end-75,by-17,34,34),PREV,0,S_LEFT,"Önceki sayfa",false);
    tool(box(end-37,by-17,34,34),NEXT,0,S_RIGHT,"Sonraki sayfa",false);
}
void inspect_event(Event e,Hit h){
    int cmd=0;
    if(e.type==EV_RELEASE&&e.button==1)cmd=h.action;
    if(e.type==EV_SCROLL){scroll_to((int)offset_+e.scroll*3*cols);return;}
    if(e.type==EV_KEY){
        switch(e.key){
            case KEY_BACKSPACE:case KEY_ESC:case KEY_F3:cmd=BACK;break;
            case KEY_PGUP:cmd=PREV;break;
            case KEY_PGDN:cmd=NEXT;break;
            case KEY_UP:scroll_to((int)offset_-cols);return;
            case KEY_DOWN:scroll_to(offset_+cols);return;
            case KEY_HOME:scroll_to(0);return;
            case KEY_END:scroll_to(end_offset());return;
            case KEY_F5:cmd=VERIFY;break;
            case KEY_C:if(e.mods&MOD_CTRL)cmd=DIGEST;break;
            case KEY_G:if(e.mods&MOD_CTRL)cmd=JUMP;break;
        }
    }
    switch(cmd){
        case BACK:inspect_open(-1);break;
        case JUMP:prompt("Konuma git","Ondalık veya 0x ile başlayan onaltılık bayt konumu.","0","Git",file,jump_to);break;
        case PREV:scroll_to((int)offset_-rows*cols);break;
        case NEXT:scroll_to(offset_+rows*cols);break;
        case SCRUB:scroll_to((i64)(e.y-h.r.y-h.index/2)*end_offset()/max(1,h.r.h-h.index));break;
        case EXPORT:launch(APP_TRANSFER,file);break;
        case VERIFY:
            *signature=0;
            if(busy)busy=false;else busy=filehash_start(&check,file);
            dirty=true;break;
        case DIGEST:if(*signature){COPY(clipboard,signature);clipboard_record();toast(S_CHECK,"SHA-256 özeti kopyalandı.");}break;
    }
}
