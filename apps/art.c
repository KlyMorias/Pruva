/* The document owns its frame history. Imported photographs and pasted
 * captures always open detached, so the first edit creates a new file. */
#include "apps.h"
#include "canvas.h"
#include "picker.h"
#include "publish.h"

enum {CANVAS=1,BRUSH,INK,SIZE,UNDO,CLEAR,SAVE,NEW,ALBUM,MORE,REDO,TURN,MIRROR,
    AS,EXPORT,PDF,RESIZE,CUSTOM,RESET,DISMISS,PASTE,OPEN};
enum {PEN=1,RUBBER,LINE,RECTANGLE,ARROW,MARKER,TYPE,ELLIPSE,CROP,MOSAIC,POUR,DROPPER,HAND};
typedef struct {int icon,key;const char *name,*tip;} Brush;
static const Brush brushes[]={
    {0},
    {S_PEN,KEY_B,"Kalem","Kalem   B"},{S_ERASER,KEY_E,"Silgi","Silgi   E"},
    {S_LINE,KEY_L,"Çizgi","Çizgi   L"},{S_RECTANGLE,KEY_R,"Dikdörtgen","Dikdörtgen   R"},
    {S_LEADER,KEY_A,"Ok","Ok   A"},{S_MARKER,KEY_H,"Vurgula","Fosforlu kalem   H"},
    {S_TYPE,KEY_T,"Metin","Metin   T"},{S_OVAL,KEY_O,"Elips","Elips   O"},
    {S_CROP,KEY_C,"Kırp","Kırp   C"},{S_MOSAIC,KEY_X,"Mozaik","Mozaik   X"},
    {S_POUR,KEY_F,"Dolgu","Dolgu   F"},{S_EYEDROP,KEY_I,"Renk seç","Renk seç   I"},
    {S_HAND,KEY_G,"Taşı","Yakınlaştırılmış resmi taşı   G"}
};
enum {DRAWING_TAG=0x5041};
static Canvas doc;
static int image_id=-1;
static bool modified,drawing,more;
static u64 stroke_at;
static Rect paper,view;
static Color colours[]={0x15243d,0x5e7392,0x145fd5,0x8450dc,0xda3673,0xff5542,0xf9a427,0xffda48,0x1cb889,0x20cce1,WHITE,0x0b6764};
static int colour=2,brush=PEN,brush_size=4;
static int oldx,oldy,firstx,firsty;
static int zoom=100,pan_x,pan_y;
static const int sizes[]={2,4,8};
static void reset(void){zoom=100;pan_x=pan_y=0;dirty=true;}
static void change(void){modified=true;stroke_at=now;dirty=true;}
static const char *write(int id){
    Plane *p=canvas_now(&doc);
    if(!p->data)return "Tuval açılamadı.";
    bool png=name_suffix(node(id)->name,".png");
    int cap=png?min(4<<20,(p->w*3+1)*p->h*6/5+512):(int)bitmap_header(p->w,p->h).size;
    u8 *buf=page_acquire(cap);
    if(!buf)return "Kayıt için yeterli bellek yok.";
    u32 size=png?canvas_png(p,buf,cap):canvas_bmp(p,buf,cap);
    bool ok=size&&fs_write(id,buf,size);
    page_release(buf);
    if(!size&&png)return "PNG oluşturulamadı (4 MiB). BMP olarak kaydet.";
    if(!ok)return "Çizim kaydedilemedi. Boş alanı kontrol et.";
    node(id)->tag=DRAWING_TAG;
    image_id=id;modified=false;dirty=true;
    if(prefs.wall==4&&prefs.wall_file==id)picture_wall();
    logf_("Paint: saved id=%d %dx%d %s bytes=%u\n",id,p->w,p->h,png?"PNG":"BMP",size);
    return NULL;
}
static bool store(bool explicit){
    if(!modified){
        if(!explicit)return true;
        if(is_art(image_id)){
            bool ok=!volume||fs_save();
            toast(ok?S_CHECK:S_WARNING,ok?"Çizim zaten kaydedildi.":"Disk kaydı başarısız.");
            return ok;
        }
    }
    if(!doc.count)return false;
    bool fresh=!is_art(image_id);
    int id=fresh?fs_unique(FS_PICTURES,NODE_PICTURE,"Çizim",".bmp"):image_id;
    const char *error=id<0?"Resimler klasöründe yer yok.":write(id);
    if(error){
        if(fresh&&id>=0){fs_trash(id);fs_remove(id);}
        toast(S_WARNING,error);stroke_at=now+18000;return false;
    }
    if(explicit){
        bool ok=!volume||fs_save();
        toast(ok?S_CHECK:S_WARNING,ok?(volume?"Çizim diske kaydedildi.":"Çizim belleğe kaydedildi."):"Disk kaydı başarısız.");
        return ok;
    }
    return true;
}
static const char *copy_drawing(int context,int parent,const char *title){
    (void)context;
    char name[FS_NAME];
    if(name_suffix(title,".bmp")||name_suffix(title,".png"))COPY(name,title);
    else if(strlen(title)>FS_NAME-5)return "Daha kısa bir ad seç.";
    else FMT(name,"%s.bmp",title);
    int id=fs_create(parent,NODE_PICTURE,name);
    if(id<0)return "Bu ad kullanılıyor veya klasör dolu.";
    const char *error=write(id);
    if(error){fs_trash(id);fs_remove(id);return error;}
    if(volume&&!fs_save())toast(S_WARNING,"Çizim bellekte kaldı. Disk kaydı başarısız.");
    else toast(S_CHECK,"Çizimin bir kopyası kaydedildi.");
    return NULL;
}
static void paint_as(void){
    char name[FS_NAME];
    int parent=is_art(image_id)?node(image_id)->parent:FS_PICTURES;
    if(fs_spare_name(parent,is_art(image_id)?node(image_id)->name:"Çizim.bmp",name))
        picker_save(image_id,NODE_PICTURE,parent,name,copy_drawing);
    else toast(S_WARNING,"Yeni dosya için ad bulunamadı.");
}
void painting_tick(void){
    /* input_poll updates pointer_buttons before queued release events reach
     * the app. Ownership lasts until ui_event dispatches the release. */
    if(drawing&&(pressed.owner!=APP_PAINT||pressed.action!=CANVAS)){drawing=false;dirty=true;}
    if(!picker_active()&&windows[APP_PAINT].open&&modified&&now>=stroke_at+1300&&!pointer_buttons)store(false);
    if(prefs.wall==4&&!is_art(prefs.wall_file)){prefs.wall=0;set_wallpaper(prefs.wall);fs_change();dirty=true;}
}
bool paint_close(void){return store(false);}
bool paint_end(void){
    if(!paint_close())return false;
    canvas_close(&doc);image_id=-1;drawing=more=false;
    return true;
}
bool paint_allow_trash(int id){
    if(image_id<0||!fs_child(id,image_id))return true;
    if(!store(false))return false;
    image_id=-1;
    return true;
}
static void attach(int id){
    image_id=id;modified=drawing=more=false;reset();
}
static bool blank(int w,int h){
    if(!store(false)||!canvas_begin(&doc,w,h,NULL))return false;
    attach(-1);
    logf_("Paint: blank %dx%d\n",w,h);return true;
}
static bool load_image(int id,bool paste){
    int w,h;bool scaled;Color *data;
    if(!store(false)||!picture_canvas(id,&data,&w,&h,&scaled))return false;
    if(!canvas_begin(&doc,w,h,data)){page_release(data);return false;}
    bool native=!paste&&!scaled&&node(id)->tag==DRAWING_TAG&&
                (name_suffix(node(id)->name,".bmp")||name_suffix(node(id)->name,".png"));
    attach(native?id:-1);
    if(scaled)toast(S_INFO,"Büyük görsel küçültüldü. Aslı korunuyor.");
    logf_("Paint: opened id=%d %dx%d paste=%d scaled=%d\n",id,w,h,paste,scaled);
    return true;
}
void paint_begin(int arg){
    if(arg>=0&&is_art(arg)){
        if(load_image(arg,false))return;
        toast(S_WARNING,"Görsel Çizim’de açılamadı.");
        if(doc.count)return;
    }
    if(!doc.count||arg==-2)if(!blank(CW,CH))toast(S_WARNING,"Tuval için bellek açılamadı.");
}
static bool failed(bool ok){
    if(!ok)toast(S_WARNING,"Çizim için yeterli bellek yok.");
    return !ok;
}
static void report(void){
    Plane *p=canvas_now(&doc);
    logf_("Paint: frame=%d of=%d size=%dx%d\n",doc.index+1,doc.count,p->w,p->h);
}
static void transform(int action){
    bool ok=action==UNDO||action==REDO?canvas_step(&doc,action==UNDO?-1:1):
            !failed(canvas_rotate(&doc,action==MIRROR));
    if(ok){reset();change();report();}
}
static void dot(int x,int y){
    int r=brush==RUBBER?brush_size*2:brush==MARKER?brush_size*3:brush_size;
    Color ink=brush==RUBBER?WHITE:colours[colour];
    Plane *p=canvas_now(&doc),*base=canvas_before(&doc);
    for(int j=max(0,y-r);j<min(p->h,y+r+1);j++)for(int i=max(0,x-r);i<min(p->w,x+r+1);i++){
        int d=(i-x)*(i-x)+(j-y)*(j-y),k=j*p->w+i;
        if(d>r*r)continue;
        if(brush==MARKER&&base)p->data[k]=mix(base->data[k],ink,91);
        else p->data[k]=ink;
    }
}
static void stroke(int x0,int y0,int x1,int y1){
    int n=max(1,max(abs_i(x1-x0),abs_i(y1-y0)));
    for(int i=0;i<=n;i++)dot(x0+(x1-x0)*i/n,y0+(y1-y0)*i/n);
}
static void ellipse(int x,int y){
    int w=abs_i(firstx-x),h=abs_i(firsty-y),l=min(firstx,x),t=min(firsty,y);
    if(!w||!h){stroke(firstx,firsty,x,y);return;}
    for(int i=0;i<=w;i++){
        int dy=(int)(0.5f+h*rootf((float)(i*(w-i)))/w);
        dot(l+i,t+h/2+dy);dot(l+i,t+(h+1)/2-dy);
    }
    for(int j=0;j<=h;j++){
        int dx=(int)(0.5f+w*rootf((float)(j*(h-j)))/h);
        dot(l+w/2+dx,t+j);dot(l+(w+1)/2-dx,t+j);
    }
}
static void arrowhead(int x,int y){
    int dx=x-firstx,dy=y-firsty;
    int len=max(1,(int)rootf(dx*dx+dy*dy));
    int wing=min(len/2,brush_size*6+10);
    int a=dx*wing/len,b=dy*wing/len;
    stroke(x,y,x-a+b/2,y-b-a/2);stroke(x,y,x-a-b/2,y-b+a/2);
}
static bool stamp(int unused,const char *value){
    (void)unused;
    int font=brush_size==2?B16:brush_size==4?B24:B36;
    Plane *p=canvas_now(&doc);
    int width=tw(font,value),height=font_size(font);
    if(width>p->w||height+4>p->h){modal_error("Metin sığmıyor. Daha kısa yaz veya küçük boyu seç.");return false;}
    if(!canvas_copy(&doc)){modal_error("Yeterli bellek yok.");return false;}
    p=canvas_now(&doc);
    int margin=(height+4)/2;
    text_to(p->data,p->w,box(0,0,p->w,p->h),clamp(firstx,0,p->w-width),clamp(firsty,margin,p->h-margin),
            font,colours[colour],value);
    change();report();return true;
}
static bool dimensions(int unused,const char *s){
    (void)unused;
    int w=0,h=0;
    while(*s>='0'&&*s<='9'&&w<=CANVAS_AXIS)w=w*10+*s++-'0';
    while(*s==' ')s++;
    if(*s=='x'||*s=='X'||*s=='*')s++;
    else if((u8)s[0]==0xc3&&(u8)s[1]==0x97)s+=2;
    else{modal_error("Genişlik ile yükseklik arasına x koy.");return false;}
    while(*s==' ')s++;
    while(*s>='0'&&*s<='9'&&h<=CANVAS_AXIS)h=h*10+*s++-'0';
    while(*s==' ')s++;
    if(*s||!canvas_fits(w,h)){modal_error("1920x1080 gibi yaz. En çok 2.621.440 piksel.");return false;}
    if(!blank(w,h)){modal_error("Tuval açılamadı. Bellek ve depolama alanını kontrol et.");return false;}
    return true;
}
static bool custom(int unused,const char *s){
    (void)unused;
    if(*s=='#')s++;
    int c=0;
    if(strlen(s)!=6){modal_error("Altı basamak kullan.");return false;}
    while(*s){
        int d=*s++;
        if(d>='0'&&d<='9')d-='0';
        else if((d|32)>='a'&&(d|32)<='f')d=(d|32)-'a'+10;
        else{modal_error("0–9 ve A–F ile bir renk gir.");return false;}
        c=c*16+d;
    }
    colour=COUNT(colours)-1;colours[colour]=c;
    if(brush==RUBBER||brush==DROPPER)brush=PEN;
    dirty=true;return true;
}

static Rect region(void){
    return box(min(firstx,oldx),min(firsty,oldy),abs_i(oldx-firstx)+1,abs_i(oldy-firsty)+1);
}
static void apply_region(void){
    Rect r=region();
    if(r.w<2||r.h<2)return;
    if(brush==CROP){
        if(failed(canvas_crop(&doc,r)))return;
        reset();
    }else{
        if(failed(canvas_copy(&doc)))return;
        canvas_blocks(canvas_now(&doc),r,brush_size*4);
    }
    change();report();
}
static void draw_at(Event e){
    Plane *p=canvas_now(&doc);
    if(!p->data||!paper.w||!paper.h)return;
    if(brush==HAND){
        if(e.type==EV_PRESS){oldx=e.x;oldy=e.y;drawing=true;}
        pan_x+=e.x-oldx;pan_y+=e.y-oldy;oldx=e.x;oldy=e.y;dirty=true;
        return;
    }
    int x=clamp((e.x-paper.x)*p->w/paper.w,0,p->w-1);
    int y=clamp((e.y-paper.y)*p->h/paper.h,0,p->h-1);
    if(e.type==EV_PRESS){
        firstx=oldx=x;firsty=oldy=y;
        if(brush==DROPPER){
            colour=COUNT(colours)-1;colours[colour]=p->data[y*p->w+x];brush=PEN;dirty=true;return;
        }
        if(brush==TYPE){prompt("Metin ekle","Boyutu araç çubuğundaki üç nokta ile seçebilirsin.","","Ekle",0,stamp);return;}
        if(brush==POUR){
            if(p->data[y*p->w+x]!=colours[colour]&&!failed(canvas_fill(&doc,x,y,colours[colour]))){change();report();}
            return;
        }
        if(brush!=CROP&&brush!=MOSAIC&&failed(canvas_copy(&doc)))return;
        drawing=true;
    }else if(x==oldx&&y==oldy)return;
    if(brush==CROP||brush==MOSAIC){oldx=x;oldy=y;dirty=true;return;}
    p=canvas_now(&doc);
    if(brush==LINE||brush==RECTANGLE||brush==ARROW||brush==ELLIPSE){
        Plane *previous=canvas_before(&doc);
        if(!previous||previous->w!=p->w||previous->h!=p->h){drawing=false;return;}
        memcpy(p->data,previous->data,p->w*p->h*4);
        if(brush==RECTANGLE){
            stroke(firstx,firsty,x,firsty);stroke(firstx,y,x,y);
            stroke(firstx,firsty,firstx,y);stroke(x,firsty,x,y);
        }else if(brush==ELLIPSE)ellipse(x,y);
        else{stroke(firstx,firsty,x,y);if(brush==ARROW)arrowhead(x,y);}
    }else stroke(oldx,oldy,x,y);
    oldx=x;oldy=y;change();
}
bool paint_release(Event e){
    if(e.button!=1||!drawing||pressed.owner!=APP_PAINT||pressed.action!=CANVAS)return false;
    draw_at(e);
    if(brush==CROP||brush==MOSAIC)apply_region();
    drawing=false;dirty=true;
    return true;
}
static void magnify(int next,int mx,int my){
    next=clamp(next,100,800);
    int dx=mx-cx(view),dy=my-cy(view);
    pan_x=dx-((dx-pan_x)*next)/zoom;pan_y=dy-((dy-pan_y)*next)/zoom;
    zoom=next;dirty=true;
}
static Rect fit(int w,int h){
    int width=view.w,height=view.h;
    if(width*h<height*w)height=max(1,width*h/w);
    else width=max(1,height*w/h);
    width=width*zoom/100;height=height*zoom/100;
    int dx=max(0,(width-view.w)/2),dy=max(0,(height-view.h)/2);
    pan_x=clamp(pan_x,-dx,dx);pan_y=clamp(pan_y,-dy,dy);
    return box(cx(view)-width/2+pan_x,cy(view)-height/2+pan_y,width,height);
}
static void march(Plane *p){
    Rect r=region();
    int l=paper.x+r.x*paper.w/p->w,t=paper.y+r.y*paper.h/p->h;
    int b=paper.y+(bottom(r)*paper.h+p->h-1)/p->h;
    int a=paper.x+(right(r)*paper.w+p->w-1)/p->w;
    Rect selected=box(l,t,a-l,b-t);
    if(brush==CROP){
        fill(box(paper.x,paper.y,paper.w,t-paper.y),0x030f24,128);
        fill(box(paper.x,b,paper.w,bottom(paper)-b),0x030f24,128);
        fill(box(paper.x,t,l-paper.x,b-t),0x030f24,128);
        fill(box(a,t,right(paper)-a,b-t),0x030f24,128);
    }else fill(selected,th.accent,82);
    border(inset(selected,-1),0,0x142637,244);border(selected,0,WHITE,255);
    char info[32];FMT(info,"%d × %d",r.w,r.h);
    int size=tw(B13,info)+24;
    Rect chip=box(clamp(l,view.x,right(view)-size),clamp(t-36,view.y,bottom(view)-32),size,29);
    rounded(chip,14,0x0d1e33,218);center(cx(chip),cy(chip),B13,WHITE,info);
}
typedef struct {int action,icon;const char *name,*tip;} Command;
static const Command commands[]={
    {TURN,S_ROTATE,"Döndür","90° döndür   Ctrl + R"},{MIRROR,S_FLIP,"Yansıt","Yatay yansıt   Ctrl + M"},
    {REDO,S_REDO,"Yinele","Yinele   Ctrl + Y"},{CUSTOM,S_PALETTE,"Özel renk","Renk kodu gir"},
    {RESET,S_ZOOM,"Sığdır","Ekrana sığdır   Ctrl + 0"},
    {OPEN,S_FOLDER,"Dosya aç","Aç   Ctrl + O"},{PASTE,S_COPY,"Yapıştır","Panodan aç   Ctrl + V"},
    {RESIZE,S_PLUS,"Özel boyut","Yeni tuval   Ctrl + Shift + N"},
    {AS,S_SAVE,"Farklı kaydet","PNG veya BMP   Ctrl + Shift + S"},
    {PDF,S_PAPER,"PDF oluştur","PDF oluştur   Ctrl + P"},
    {EXPORT,S_ARROWS,"Dışa aktar","Aktarım   Ctrl + E"}
};
static void palette(Rect r){
    hit(r,DISMISS,0);
    int h=min(45,(r.h-124)/6);
    Rect box1=box(cx(r)-min(322,r.w/2-14),r.y+52,min(644,r.w-28),h*6+18);
    panel(box1,23,true);
    hit(box1,DISMISS,0);
    int width=(box1.w-18)/4;
    for(int i=0;i<COUNT(brushes)-1+COUNT(commands);i++){
        bool tool=i<COUNT(brushes)-1;
        int j=tool?i+1:i+1-COUNT(brushes);
        int action=tool?BRUSH:commands[j].action,index=tool?j:0;
        const char *name=tool?brushes[j].name:commands[j].name;
        int icon=tool?brushes[j].icon:commands[j].icon;
        bool active=tool&&j==brush;
        Rect b=box(box1.x+9+width*(i%4),box1.y+9+h*(i/4),width-1,h-1);
        if(active||is_hot(action,index))rounded(b,12,active?th.selected:th.hover,255);
        Color col=active&&!th.dark?th.accent:th.ink;
        symbol(icon,b.x+10,cy(b)-9,18,col);
        trunc_text(b.x+37,cy(b),b.w-42,B13,col,name);
        tip(b,action,index,tool?brushes[j].tip:commands[j].tip);
    }
}
void paint_draw(Rect r){
    int x=r.x+14,y=r.y+12,end=right(r)-14;
    for(int i=1;i<=4;i++)tool(box(x+(i-1)*36,y,34,34),BRUSH,i,brushes[i].icon,brushes[i].tip,brush==i);
    for(int i=0;i<3;i++){
        Rect b=box(x+151+32*i,y+1,32,32);
        if(sizes[i]==brush_size||is_hot(SIZE,i))rounded(b,16,th.selected,255);
        circle(cx(b),cy(b),sizes[i],th.ink,255);tip(b,SIZE,i,i==0?"İnce":i==1?"Orta":"Kalın");
    }
    int pos=x+259,j=5;
    fill(box(x+250,y+7,1,20),th.faint,90);
    while(j<COUNT(brushes)&&pos+70<=end-230){
        tool(box(pos,y,34,34),BRUSH,j,brushes[j].icon,brushes[j].tip,j==brush);
        pos+=36;j++;
    }
    tool(box(pos,y,34,34),MORE,0,brush>=j?brushes[brush].icon:S_MORE,"Tüm araçlar ve dosya işlemleri   Tab",brush>=j||more);
    tool(box(end-221,y,34,34),UNDO,0,S_UNDO,"Geri al   Ctrl + Z",false);
    tool(box(end-185,y,34,34),CLEAR,0,S_TRASH,"Tuvali temizle",false);
    tool(box(end-149,y,34,34),NEW,0,S_PLUS,"Yeni çizim   Ctrl + N",false);
    tool(box(end-113,y,34,34),ALBUM,0,S_IMAGE,"Galeride aç",false);
    btn(box(end-77,y,77,34),SAVE,0,"Kaydet",0,true,false);
    Rect stage=box(r.x+10,r.y+57,r.w-20,r.h-120);
    rounded(stage,12,th.dark?0x151c2c:0xe5edf6,255);
    view=inset(stage,12);
    Plane *p=canvas_now(&doc);
    if(p->data){
        paper=fit(p->w,p->h);
        if(zoom==100)shadow(paper,0,7,32);
        Rect previous=clip;clip=intersect(view,clip);
        blit_image(paper,p->data,p->w,p->h,0);hit(paper,CANVAS,0);
        if(drawing&&(brush==CROP||brush==MOSAIC))march(p);
        clip=previous;
    }else center(cx(stage),cy(stage),B15,th.ink,"Bellek yetersiz. Pencere kapatıp yeni tuval aç.");
    int py=bottom(r)-31;
    for(int i=0;i<COUNT(colours);i++){
        int px=x+17+i*31;
        bool custom_ink=i==COUNT(colours)-1;
        circle(px,py,11,colours[i],255);
        border(box(px-11,py-11,22,22),11,0x071435,34);
        if(colour==i)border(box(px-14,py-14,28,28),14,th.ink,240);
        if(custom_ink){
            circle(px,py,8,0x081329,114);
            symbol(S_PLUS,px-7,py-7,14,WHITE);
            tip(box(px-14,py-14,28,28),CUSTOM,0,"Özel renk");
        }else hit(box(px-14,py-14,28,28),INK,i);
    }
    char label[36],ratio[20];FMT(label,"%d × %d",p->w,p->h);FMT(ratio,"%d%%",zoom);
    int stop=end-tw(M13,label)-79;
    if(stop>x+452)trunc_text(x+390,py,stop-x-396,M13,th.subtle,
                modified?"Düzenleniyor":is_art(image_id)?node(image_id)->name:brushes[brush].name);
    endtext(end-75,py,M13,th.subtle,label);
    Rect ratio_box=box(end-62,py-15,62,30);
    rounded(ratio_box,15,is_hot(RESET,0)?th.hover:th.card,242);border(ratio_box,15,th.line,189);
    center(cx(ratio_box),py,B13,th.ink,ratio);
    tip(ratio_box,RESET,0,"Sığdır  ·  Tekerlekle yakınlaştır");
    if(more)palette(r);
}

static int key_command(Event e){
    int k=e.key;
    if(e.mods&MOD_CTRL){
        switch(k){
        case KEY_O:return OPEN;
        case KEY_S:return e.mods&MOD_SHIFT?AS:SAVE;
        case KEY_Y:return REDO;
        case KEY_Z:return e.mods&MOD_SHIFT?REDO:UNDO;
        case KEY_N:return e.mods&MOD_SHIFT?RESIZE:NEW;
        case KEY_E:return EXPORT;
        case KEY_P:return PDF;
        case KEY_R:return TURN;
        case KEY_M:return MIRROR;
        case KEY_C:
            if(store(true)){clipboard_picture(image_id);toast(S_COPY,"Çizim panoya kopyalandı.");}
            break;
        case KEY_V:return PASTE;
        case KEY_0:return RESET;
        case KEY_EQUAL:case KEY_MINUS:
            magnify(k==KEY_EQUAL?zoom*5/4:zoom*4/5,cx(view),cy(view));break;
        }
    }else if(!(e.mods&(MOD_ALT|MOD_META))){
        if(k==KEY_TAB)return MORE;
        if(k==KEY_ESC)return DISMISS;
        for(int i=1;i<COUNT(brushes);i++)if(k==brushes[i].key){
            brush=i;more=false;dirty=true;return 0;
        }
    }
    return 0;
}
void paint_event(Event e,Hit h){
    if(e.type==EV_MOVE&&drawing&&h.action==CANVAS){draw_at(e);return;}
    if(drawing)return;
    if(e.type==EV_PRESS&&e.button==1&&h.action==CANVAS&&!more){draw_at(e);return;}
    if(e.type==EV_SCROLL&&!more&&inside(view,e.x,e.y)){
        magnify(e.scroll>0?zoom*4/5:zoom*5/4,e.x,e.y);return;
    }
    int a=e.type==EV_RELEASE&&e.button==1?h.action:0;
    if(e.type==EV_KEY)a=key_command(e);
    if(!a)return;
    dirty=true;
    if(a==MORE){more=!more;return;}
    more=false;
    switch(a){
        case BRUSH:brush=h.index;break;
        case INK:colour=h.index;if(brush==RUBBER||brush==DROPPER)brush=PEN;break;
        case CUSTOM:{
            char code[12];FMT(code,"#%06X",colours[colour]);
            prompt("Özel renk","Renk kodunu altı basamakla gir. Örnek #145FD5",code,"Uygula",0,custom);break;
        }
        case SIZE:brush_size=sizes[h.index];break;
        case CLEAR:{
            if(failed(canvas_copy(&doc)))return;
            Plane *p=canvas_now(&doc);for(int i=0;i<p->w*p->h;i++)p->data[i]=WHITE;
            change();break;
        }
        case SAVE:store(true);break;
        case AS:paint_as();break;
        case OPEN:
            if(store(false))picker_open(APP_PAINT,NODE_PICTURE,is_art(image_id)?node(image_id)->parent:FS_PICTURES);
            break;
        case TURN:case MIRROR:case UNDO:case REDO:transform(a);break;
        case NEW:failed(blank(CW,CH));break;
        case RESIZE:prompt("Yeni tuval","Genişlik × yükseklik. Bir kenar en çok 4096 piksel.","1920x1080","Oluştur",0,dimensions);break;
        case ALBUM:if(store(true))launch(APP_PHOTOS,image_id);break;
        case EXPORT:if(store(true))launch(APP_TRANSFER,image_id);break;
        case PDF:{
            Plane *p=canvas_now(&doc);
            if(p->data)print_image(is_art(image_id)?node(image_id)->name:"Çizim",p->data,p->w,p->h);
            break;
        }
        case PASTE:{
            int id=clipboard_picture_id();
            if(id<0)toast(S_INFO,"Galeri’de bir görsel kopyala veya ekran görüntüsü al.");
            else if(!load_image(id,true))toast(S_WARNING,"Görsel yapıştırılamadı.");
            break;
        }
        case RESET:reset();break;
    }
}
