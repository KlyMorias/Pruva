#include "pusula.h"
#include "exchange.h"
enum { BACK=1,FORWARD,HOME,RELOAD,ADDRESS,GO,SAVE,STAR,LINK,PICK,HELP,REMOVE,SCROLL,
       TAB_SELECT,TAB_CLOSE,TAB_PLUS,FIND,FIND_UP,FIND_DOWN,FIND_END,KEEP,SHOW_FILE,ETHERNET,PICTURES,PAUSE_DOWNLOAD };
static const int fonts[]={R16,B16,B20,B28};
static void history_go(int dir){
    if(tab->index_now+dir>=0&&tab->index_now+dir<tab->count){
        tab->index_now+=dir;
        web_load(tab->history[tab->index_now],false);
    }
}
static int favorite(void){
    for(int i=0;i<MAX_BOOKMARKS;i++)if(state.bookmarks[i][0]&&!strcmp(state.bookmarks[i],tab->history[tab->index_now]))return i;
    return -1;
}
static void bookmark(int remove){
    if(remove>=0){
        state.bookmarks[remove][0]=0;
        toast(S_STAR,"Yer imi kaldırıldı.");fs_change();return;
    }
    const char *url=tab->history[tab->index_now];
    if(!*url){toast(S_STAR,"Önce bir sayfa aç.");return;}
    if(strlen(url)>=sizeof(state.bookmarks[0])){toast(S_WARNING,"Adres yer imi için çok uzun.");return;}
    for(int i=0;i<MAX_BOOKMARKS;i++)if(!state.bookmarks[i][0]){
        COPY(state.bookmarks[i],url);fs_change();toast(S_STAR,"Yer imlerine eklendi.");return;
    }
    toast(S_WARNING,"10 yer imi kayıtlı. Önce birini kaldır.");
}
static void save_article(void){
    if(tab->reply.phase!=HTTP_READY||tab->problem||!tab->page||!tab->page->count){
        toast(S_INFO,"Önce bir metin sayfası aç.");return;
    }
    char content[32768];
    int n=FMT(content,"%s\n\n",tab->reply.addr.url);
    int len=article_text(tab->page,content+n,sizeof(content)-n);
    if(tab->page->shortened||len<0){
        toast(S_WARNING,"Sayfa tek bir nota sığmıyor.");return;
    }
    n+=len;
    int id=fs_unique(FS_DOCS,NODE_NOTE,"Pusula",".txt");
    if(id<0||!fs_write(id,content,n)){
        if(id>=0){fs_trash(id);fs_remove(id);}
        toast(S_WARNING,"Belgeye yetecek boş alan yok.");return;
    }
    toast(S_NOTE,"Metin Belgeler’e kaydedildi.");view_file(id);
}
static void home(Rect r){
    int w=min(720,r.w-54);
    int x=cx(r)-w/2,y=r.y+20;
    int bh=clamp(r.h/3,76,150);
    Rect hero=box(x,y,w,bh);
    picture(hero,17,W_PRUVA);
    rounded(hero,17,0x102453,89);
    app_icon(I_WEB,x+27,cy(hero)-33,66);
    text(x+108,cy(hero)-14,H32,WHITE,"Pusula");
    text(x+110,cy(hero)+20,M15,WHITE,"Web sayfaları ve indirmeler");
    y+=bh+25;
    circle(x+5,y,5,net.connected?th.good:th.faint,255);
    char detail[120];
    if(net.connected)FMT(detail,"%s   ·   IPv4 %s",net.device,net.ip);
    else if(net.disabled)COPY(detail,"Ethernet kapalı");
    else if(net.available)COPY(detail,net.link?"IP adresi bekleniyor":"Ağ kablosu takılı değil");
    else COPY(detail,"Desteklenen Ethernet kartı bulunamadı");
    text(x+20,y,M14,th.subtle,detail);
    endtext(x+w,y,M13,th.faint,"Ctrl + L");
    y+=33;
    int used=0;
    for(int j=0;j<MAX_BOOKMARKS;j++)if(*state.bookmarks[j])used++;
    if(!used){
        text(x,y,B18,th.ink,"Bir sayfa aç");
        text(x,y+29,R15,th.subtle,"Üst çubuğa bir web adresi yaz, sonra Enter’a bas.");
        text(x,y+54,R15,th.subtle,"Sık okuduğun sayfaları yıldız simgesiyle buraya ekleyebilirsin.");
        if(y+99<bottom(r)){
            text(x,y+90,M14,th.faint,"Ctrl + T yeni sekme açar. Ctrl + F sayfada arama yapar.");
        }
        tab->extent=0;
    }else{
        text(x,y,B18,th.ink,"Yer imleri");
        Rect prev=clip;
        Rect list=box(x,y+21,w,bottom(r)-y-28);
        clip=intersect(clip,list);
        tab->extent=max(0,(used+1)/2*48-list.h);tab->scroll=clamp(tab->scroll,0,tab->extent);
        int j=0;
        for(int i=0;i<MAX_BOOKMARKS;i++)if(*state.bookmarks[i]){
            Rect b=box(x+j%2*((w+10)/2),list.y+j/2*48-tab->scroll,(w-10)/2,41);j++;
            rounded(b,11,is_hot(PICK,i)?th.hover:th.field,255);hit(b,PICK,i);
            symbol(S_GLOBE,b.x+11,cy(b)-9,18,th.accent);
            const char *p=strstr(state.bookmarks[i],"://");
            trunc_text(b.x+39,cy(b),b.w-79,M14,th.ink,p?p+3:state.bookmarks[i]);
            tool(box(right(b)-35,b.y+5,29,31),REMOVE,i,S_CLOSE,"Yer imini kaldır",false);
        }
        clip=prev;
    }
}
static Rect dimensions(const Word *word,int width){
    const RasterImage *b=tab->inline_image+word->picture;
    if(!tab->pictures||!b->pixels)return box(0,0,0,0);
    int w=min(width,b->width);
    return box((width-w)/2,0,w,max(1,w*b->height/b->width));
}
static void layout(int width){
    int anchor=-1,offset=0;
    if(tab->scroll>0&&tab->visible)for(int i=0;i<tab->page->count;i++){
        Word *w=tab->page->words+i;
        if(w->y+26>tab->scroll)break;
        anchor=i;offset=tab->scroll-w->y;
    }
    int x=0,y=0,step=26;
    for(int i=0;i<tab->page->count;i++){
        Word *word=tab->page->words+i;
        if(word->control){
            int h=web_field_height(word->control);
            if(h){
                if(x)y+=step+7;
                word->x=0;word->y=y+h/2;word->width=min(530,width);
                x=width;step=h;
            }else{word->y=y;word->width=0;}
            continue;
        }
        int f=fonts[word->style],size=font_size(f),gap=word->space?tw(f," "):0;
        int w=tw(f,tab->page->text+word->offset);
        if(x&&(word->space>1||x+gap+w>width)){
            y+=step+(word->space==3?14:0);x=0;step=26;
        }
        if(word->picture){
            Rect image=dimensions(word,width);
            if(image.h)y+=image.h+9;
            w=min(w,width-36);
            word->x=(width-w+20)/2;word->y=y+13;word->width=w;
            x=width;continue;
        }
        if(x)x+=gap;
        step=max(step,size+10);
        word->x=x;word->y=y+step/2;word->width=w;x+=w;
    }
    tab->extent=y+step+55+(tab->page->shortened?30:0);
    if(anchor>=0)tab->scroll=tab->page->words[anchor].y+offset;
    tab->reflow=width;
}
static void article(Rect r){
    int width=min(730,r.w-78);
    if(tab->reflow!=width)layout(width);
    tab->visible=r.h;
    tab->scroll=clamp(tab->scroll,0,max(0,tab->extent-r.h));
    int left=cx(r)-width/2;
    Rect old=clip;clip=intersect(r,clip);
    for(int i=0;i<tab->page->count;i++){
        Word *w=tab->page->words+i;
        int x=left+w->x,y=r.y+26-tab->scroll+w->y;
        if(y<r.y-26)continue;
        if(y>bottom(r)+404)break;
        if(w->control){
            int h=web_field_height(w->control);
            if(h&&y-h/2<bottom(r))web_field_paint(w->control,box(x,y-h/2,w->width,h));
            continue;
        }
        if(w->picture){
            Rect image=dimensions(w,width);
            if(image.h){
                image.x+=left;image.y=y-22-image.h;
                const RasterImage *b=tab->inline_image+w->picture;
                blit_image(image,b->pixels,b->width,b->height,min(13,min(image.w,image.h)/2));
                if(w->link){
                    hit(image,LINK,w->link);
                    if(is_hot(LINK,w->link)||tab->link==w->link)
                        border(inset(image,-2),min(15,min(image.w,image.h)/2+2),th.accent,232);
                }
            }
            bool failed=tab->pictures&&tab->finished>=w->picture&&!image.h;
            symbol(failed?S_WARNING:S_IMAGE,x-21,y-8,16,failed?th.subtle:th.accent);
        }
        int f=fonts[w->style],h=font_size(f)+6;
        Color ink=th.ink;
        if(tab->find&&tab->match.index&&w->offset<tab->match.selected.end&&
           w->offset+(int)strlen(tab->page->text+w->offset)>tab->match.selected.start)
            rounded(box(x-2,y-h/2,w->width+4,h),5,th.dark?0x84572a:0xffdc86,243);
        if(w->link){
            if(tab->link==w->link)rounded(box(x-3,y-h/2,w->width+6,h),5,th.selected,245);
            ink=th.dark?0x8ebcff:th.accent;
            Rect area=box(x-2,y-h/2,w->width+4,h);
            hit(area,LINK,w->link);
            if(is_hot(LINK,w->link))fill(box(x,y+h/2-1,w->width,1),ink,225);
        }
        if(w->picture)trunc_text(x,y,w->width,M14,ink,tab->page->text+w->offset);
        else text(x,y,f,ink,tab->page->text+w->offset);
    }
    if(tab->page->shortened)text(left,r.y+tab->extent-tab->scroll-40,M14,th.subtle,"Okuma sınırına ulaşıldı.");
    if(tab->extent>r.h){
        int size=max(26,r.h*r.h/tab->extent);
        Rect rail=box(right(r)-13,r.y,11,r.h);
        rounded(box(rail.x+2,r.y+(i64)(r.h-size)*tab->scroll/(tab->extent-r.h),6,size),3,th.faint,140);
        hit(rail,SCROLL,0);
    }
    clip=old;
}
static void message(Rect r,int sym,const char *title,const char *msg){
    int x=cx(r),y=cy(r)-12;
    circle(x,y-46,30,th.selected,255);
    symbol(sym,x-16,y-62,32,th.dark?th.ink:th.accent);
    center(x,y+13,B21,th.ink,title);
    if(tw(R15,msg)<r.w-36)center(x,y+48,R15,th.subtle,msg);
    else trunc_text(r.x+18,y+48,r.w-36,R14,th.subtle,msg);
    if(!loading(tab)&&r.h>=242)btn(box(x-75,y+81,150,40),RELOAD,0,"Tekrar dene",S_REFRESH,false,false);
}

static void tab_strip(Rect r){
    int step=min((r.w-55)/web_count,214);
    for(int i=0;i<web_count;i++){
        const WebTab *v=tabs[i];
        bool selected=v==tab;
        Rect chip=box(r.x+10+i*step,r.y+6,step-4,32);
        if(selected||is_hot(TAB_SELECT,i))rounded(chip,15,selected?th.card:th.hover,245);
        int image=v->problem||v->reply.phase==HTTP_ERROR?S_WARNING:v->reply.paused?S_PAUSE:v->reply.streamed?(v->saved>=0?S_CHECK:S_DOWNLOAD):loading(v)?S_REFRESH:v->file?S_DOWNLOAD:
                  v->reply.phase==HTTP_IDLE?S_HOME:v->reply.addr.secure?S_LOCK:S_GLOBE;
        int left=chip.x+10;
        if(step>=126){
            symbol(image,left,cy(chip)-8,16,selected?th.accent:th.subtle);
            left+=22;
        }
        const char *title=(v->file||v->reply.streamed)&&*v->filename?v->filename:v->page&&*v->page->title?v->page->title:
                          *v->reply.addr.host?v->reply.addr.host:"Yeni sekme";
        trunc_text(left,cy(chip),right(chip)-left-31,selected?B13:M13,selected?th.ink:th.subtle,title);
        if(v->reply.streamed&&v->reply.phase==HTTP_WAITING&&v->reply.length){
            int w=chip.w-28;
            int progress=clamp((u64)w*v->reply.received/v->reply.length,1,w);
            fill(box(chip.x+14,bottom(chip)-2,w,2),th.line,175);
            fill(box(chip.x+14,bottom(chip)-2,progress,2),v->reply.paused?th.subtle:th.accent,255);
        }
        hit(chip,TAB_SELECT,i);
        tool(box(right(chip)-29,chip.y+3,26,26),TAB_CLOSE,i,S_CLOSE,"Sekmeyi kapat · Ctrl + W",false);
    }
    tool(box(r.x+12+web_count*step,r.y+5,32,32),TAB_PLUS,0,S_PLUS,"Yeni sekme · Ctrl + T",false);
}
static void edit_box(Rect bar,const char *s,int caret,bool focus,bool all,const char *hint,int sym){
    rounded(bar,16,th.card,255);border(bar,16,focus?th.accent:th.line,245);
    symbol(sym,bar.x+11,cy(bar)-9,18,sym==S_LOCK?th.good:th.subtle);
    Rect area=box(bar.x+36,bar.y,bar.w-70,bar.h);
    Rect old=clip;clip=intersect(clip,area);
    int caret_x=twn(M14,s,caret);
    int start=area.x-(focus?max(0,caret_x-area.w+3):0);
    if(focus&&all)rounded(box(start,cy(bar)-11,tw(M14,s),22),3,th.selected,255);
    text(start,cy(bar),M14,*s?th.ink:th.faint,*s?s:hint);
    if(focus&&!all&&foreground()==APP_WEB)fill(box(start+caret_x,cy(bar)-10,1,21),th.accent,255);
    clip=old;
}
static void lookup(int direction){
    WebTab *t=tab;
    if(!t->page)return;
    t->link=0;
    int from=direction>0?t->match.selected.end:direction<0?t->match.selected.start:0;
    t->match=(Search){0};
    if(!*t->query||!t->page->used)return;
    int bytes=t->page->used;
    char *plain=page_acquire(bytes);
    if(!plain){toast(S_WARNING,"Arama için bellek yetersiz.");return;}
    /* Keep word offsets aligned with the article while matching phrases. */
    memcpy(plain,t->page->text,bytes);
    for(int i=0;i<bytes-1;i++)if(!plain[i])plain[i]=' ';
    t->match=text_search(plain,t->query,false,from,direction<0);
    page_release(plain);
    if(t->match.count){
        for(int i=0;i<t->page->count;i++){
            Word *w=t->page->words+i;
            if(!w->control&&w->offset+(int)strlen(t->page->text+w->offset)>t->match.selected.start){
                t->scroll=w->y+26-t->visible/3;break;
            }
        }
    }
    if(direction)logf_("Pusula: match=%d total=%d\n",t->match.index,t->match.count);
}
static void search_bar(Rect bar){
    int pos=bar.x+18;
    Rect field=box(pos,bar.y+3,bar.w-246,33);
    edit_box(field,tab->query,tab->query_pos,true,tab->find_all,"Sayfada bul",S_SEARCH);
    hit(field,FIND,0);
    char result[32];FMT(result,"%d / %d",tab->match.index,tab->match.count);
    endtext(right(bar)-134,bar.y+19,M14,th.subtle,result);
    tool(box(right(bar)-122,bar.y+3,32,32),FIND_UP,0,S_UP,"Önceki · Shift + Enter",false);
    tool(box(right(bar)-86,bar.y+3,32,32),FIND_DOWN,0,S_DOWN,"Sonraki · Enter",false);
    tool(box(right(bar)-45,bar.y+3,32,32),FIND_END,0,S_CLOSE,"Kapat · Esc",false);
}
static void direct_download(Rect r){
    const Response *d=&tab->reply;
    int id=tab->saved;
    bool saved=id>=FS_FIRST&&node(id)&&file_revision[id]==tab->saved_version&&!fs_child(FS_TRASH,id);
    bool offer=d->phase==HTTP_OFFER,done=d->phase==HTTP_READY;
    bool pending=saved&&tab->save_pending&&fs_failed;
    bool busy=offer&&transfer_busy();
    int w=min(538,r.w-36),h=min(252,r.h-20);
    Rect b=box(cx(r)-w/2,cy(r)-h/2,w,h);
    int x=b.x+25,y=b.y+24,edge=right(b)-25,by=bottom(b)-63;
    rounded(b,23,th.surface,240);border(b,23,th.line,196);
    app_icon(saved?I_FOLDER:I_DOC,x,y,53);
    const char *title=pending?"Disk kaydı bekliyor":offer?"Büyük dosya":done?(saved?"İndirme tamamlandı":"Dosya taşındı veya silindi"):d->paused?"Duraklatıldı":"İndiriliyor";
    char total[28],count[28],detail[128];
    size_str(total,sizeof total,d->length);
    trunc_text(x+70,y+13,w-143-tw(B14,total),B21,th.ink,title);
    endtext(edge,y+14,B14,th.subtle,total);
    trunc_text(x+70,y+42,w-123,M14,th.subtle,saved?node(id)->name:tab->filename);
    int line=y+83;
    if(offer){
        symbol(d->addr.secure?S_LOCK:S_GLOBE,x,line-9,18,d->addr.secure?th.good:th.subtle);
        FMT(detail,"%s   ·   %s",d->addr.secure?"HTTPS":"Şifresiz HTTP",d->addr.authority);
        trunc_text(x+26,line,w-78,M14,th.ink,detail);
        if(by-line>=63)trunc_text(x,line+34,w-50,R14,th.subtle,busy?
            "Başka bir aktarım sürüyor. Bitince bu dosyayı indirebilirsin.":
            "Onaylarsan dosya doğrudan bu profile indirilecek.");
        btn(box(x,by,130,40),RELOAD,0,"Vazgeç",0,false,false);
        if(busy)endtext(edge,by+20,B14,th.subtle,"Aktarım bekleniyor");
        else btn(box(edge-173,by,173,40),KEEP,0,"İndir   Ctrl + S",S_DOWNLOAD,true,false);
    }else if(done){
        if(saved)FMT(detail,"Konum   ·   %s",node(node(id)->parent)->name);
        else COPY(detail,"Bu indirmeyi görmek için yeniden yükle.");
        trunc_text(x,line,w-50,M14,th.subtle,detail);
        if(by-line>=63&&saved)text(x,line+34,R14,pending?th.bad:th.subtle,pending?
            "Kapatmadan önce Ayarlar → Depolama ile tekrar kaydet.":
            "Dosyanın tamamı diske yazıldı ve tekrar okundu.");
        btn(box(edge-180,by,180,40),saved?SHOW_FILE:RELOAD,0,
            saved?"Klasörde göster":"Tekrar yükle",saved?S_FOLDER:S_REFRESH,true,false);
    }else{
        Rect bar=box(x,line,w-50,9);
        rounded(bar,5,th.line,255);
        int pct=d->length?(int)((u64)d->received*100/d->length):0;
        if(d->received)rounded(box(x,line,max(8,(int)((u64)bar.w*d->received/d->length)),9),5,d->paused?th.subtle:th.accent,255);
        if(by-line>=52){
            size_str(count,sizeof count,d->received);
            FMT(detail,"%s / %s",count,total);
            if(d->paused)CAT(detail,"   ·   En fazla 2 dakika");
            else if(tab->rate){
                char rate[28];size_str(rate,sizeof rate,tab->rate);
                CAT(detail,"   ·   ");CAT(detail,rate);CAT(detail,"/sn");
            }
            trunc_text(x,line+33,w-116,M14,th.subtle,detail);
            FMT(detail,"%%%d",pct);endtext(edge,line+33,B14,th.ink,detail);
        }
        btn(box(x,by,150,40),RELOAD,0,"İptal et   Esc",S_CLOSE,false,false);
        btn(box(edge-172,by,172,40),PAUSE_DOWNLOAD,0,d->paused?"Sürdür":"Duraklat",
            d->paused?S_PLAY:S_PAUSE,true,false);
    }
}
static void download_view(Rect r){
    int footer=bottom(r)-73;
    int x=cx(r),y=(r.y+footer)/2;
    if(tab->preview){
        int w=r.w-48,h=max(12,footer-r.y-27);
        if((i64)w*tab->height>(i64)h*tab->width)w=max(1,h*tab->width/tab->height);
        else h=max(1,w*tab->height/tab->width);
        blit_image(box(x-w/2,y-h/2,w,h),tab->preview,tab->width,tab->height,13);
    }else{
        app_icon(I_DOC,x-27,y-51,54);
        center(x,y+26,B18,th.ink,tab->preview_pending?"Önizleme hazırlanıyor":"Dosya hazır");
        if(footer-y>64)center(x,y+52,M14,th.subtle,"Kaydetmeden kapatırsan bu kopya silinir.");
    }
    fill(box(r.x+15,footer,r.w-30,1),th.line,255);
    int id=tab->saved;
    bool saved=id>=FS_FIRST&&node(id)&&file_revision[id]==tab->saved_version&&!fs_child(FS_TRASH,id);
    const char *name=saved?node(id)->name:tab->filename;
    char size[28],state_[120];size_str(size,sizeof size,tab->reply.length);
    FMT(state_,"%s   ·   %s",size,saved?node(node(id)->parent)->name:"Yalnızca bellekte");
    trunc_text(r.x+25,footer+23,r.w-240,B16,th.ink,name);
    trunc_text(r.x+25,footer+48,r.w-240,M13,th.subtle,state_);
    if(saved)btn(box(right(r)-185,footer+16,163,39),SHOW_FILE,0,"Klasörde göster",S_FOLDER,true,false);
    else btn(box(right(r)-177,footer+16,155,39),KEEP,0,"Kaydet",S_DOWNLOAD,true,false);
}
void web_draw(Rect r){
    if(!tab)return;
    int height=88+(tab->find?44:0);
    fill(box(r.x,r.y,r.w,height),th.surface,227);
    tab_strip(r);
    int x=r.x+13,y=r.y+45;
    tool(box(x,y,33,33),BACK,0,S_LEFT,"Geri",false);
    tool(box(x+35,y,33,33),FORWARD,0,S_RIGHT,"İleri",false);
    tool(box(x+70,y,33,33),HOME,0,S_HOME,"Başlangıç",false);
    tool(box(x+105,y,33,33),RELOAD,0,loading(tab)?S_CLOSE:S_REFRESH,loading(tab)?"Durdur":"Yenile",false);
    Rect bar=box(x+147,y-1,r.w-247,35);
    Response *reply=&tab->reply;
    bool lock=reply->addr.secure&&(reply->phase==HTTP_READY||reply->streamed)&&reply->phase!=HTTP_ERROR&&!tab->problem&&!tab->focus&&!strcmp(tab->field,reply->addr.url);
    edit_box(bar,tab->field,tab->caret,tab->focus,tab->select_all,"Web adresi yaz",lock?S_LOCK:S_GLOBE);
    hit(bar,ADDRESS,0);
    tool(box(right(bar)-34,y+1,31,31),GO,0,S_ARROW,"Adrese git",false);
    tool(box(right(r)-83,y,33,33),STAR,0,S_STAR,"Yer imi",favorite()>=0);
    bool file=tab->file||reply->streamed;
    if(!reply->streamed||reply->phase==HTTP_OFFER)
        tool(box(right(r)-45,y,33,33),SAVE,0,file?S_DOWNLOAD:S_NOTE,file?"Dosyayı kaydet":"Metni Notlar’a kaydet",false);
    if(tab->find)search_bar(box(r.x,r.y+86,r.w,40));
    Rect doc=box(r.x,r.y+height,r.w,r.h-height-33);
    Rect old=clip;clip=intersect(clip,doc);
    fill(doc,th.card,255);fill(box(doc.x,doc.y,doc.w,1),th.line,220);
    if(*tab->draft)web_review_paint(doc);
    else if(reply->phase==HTTP_IDLE)home(doc);
    else if(reply->phase==HTTP_ERROR||tab->problem)
        message(doc,S_WARNING,reply->streamed?"İndirme tamamlanamadı":"Sayfa açılamadı",tab->problem?tab->problem:reply->error);
    else if(reply->streamed)direct_download(doc);
    else if(loading(tab)){
        const char *info[]={"","Alan adı aranıyor","Sunucuya bağlanılıyor","Sertifika denetleniyor","Belge alınıyor"};
        message(doc,S_GLOBE,tab->queued?"Sırada bekliyor":info[reply->phase],reply->addr.host);
        fill(box(doc.x,doc.y,doc.w*reply->phase/5,2),th.accent,255);
    }else if(tab->file)download_view(doc);
    else if(!tab->page||!tab->page->count)message(doc,S_FILE,"Görüntülenecek metin yok","Bu sayfa betik veya başka bir tarayıcı özelliği gerektirebilir.");
    else article(doc);
    clip=old;
    int by=bottom(r)-17;
    char status[170];
    if(reply->phase==HTTP_READY&&!tab->problem)
        FMT(status,"%s   ·   %d   ·   %d bayt",reply->addr.secure?"TLS 1.2":"HTTP  /  Şifresiz",reply->status,reply->length);
    else if(reply->phase==HTTP_OFFER)COPY(status,"Onay bekleniyor   ·   Esc ile vazgeç");
    else if(reply->streamed&&loading(tab))COPY(status,reply->paused?
        "Duraklatıldı   ·   Boşluk ile sürdür":"Diske indiriliyor   ·   Boşluk ile duraklat");
    else COPY(status,"Metin modu");
    if(tab->page&&tab->link>0&&tab->link<=tab->page->nlinks)COPY(status,tab->page->links[tab->link]);
    if(tab->page&&hover.owner==APP_WEB&&hover.action==LINK&&hover.index>0&&hover.index<=tab->page->nlinks)
        COPY(status,tab->page->links[hover.index]);
    if(*tab->draft){
        COPY(status,"Adres önizlemesi   ·   Esc ile forma dön");
    }else if(tab->control&&web_field_active(tab->page,tab->control)){
        const WebField *field=tab->page->field+tab->control;
        COPY(status,field->type==FIELD_TEXT?"Enter ile gözden geçir   ·   Tab ile ilerle":
             field->type==FIELD_SELECT?"Yön tuşları ile seç   ·   Tab ile ilerle":"Boşluk ile seç   ·   Tab ile ilerle");
    }
    bool images=tab->page&&tab->page->images&&!*tab->draft;
    if(images){
        char desc[64];
        if(!tab->pictures)FMT(desc,"Görseller  ·  %d",tab->page->images);
        else if(tab->finished==tab->page->images)FMT(desc,"%d / %d görsel",tab->received,tab->page->images);
        else FMT(desc,"Yükleniyor  %d / %d",tab->finished,tab->page->images);
        Rect button=box(right(r)-326,by-13,148,26);
        bool hot=is_hot(PICTURES,0);
        rounded(button,13,tab->pictures?th.selected:hot?th.hover:th.field,240);
        symbol(S_IMAGE,button.x+11,by-8,16,tab->pictures?th.accent:th.subtle);
        text(button.x+34,by,M12,th.ink,desc);
        hit(button,PICTURES,0);
        if(hot)COPY(status,tab->pictures?"Görselleri gizle  ·  Ctrl + I":"Bu siteden görsel yükle  ·  Ctrl + I");
    }
    trunc_text(r.x+20,by,r.w-(images?358:200),M12,th.subtle,status);
    if(tab->page&&tab->page->count&&!*tab->draft)tool(box(right(r)-173,by-14,29,28),FIND,0,S_SEARCH,"Sayfada bul · Ctrl + F",tab->find);
    symbol(net.connected?S_NET:S_OFFLINE,right(r)-128,by-8,16,th.subtle);
    endtext(right(r)-22,by,M12,th.subtle,net.connected?"Ethernet":"Çevrimdışı");
    hit(box(right(r)-136,by-12,126,24),ETHERNET,0);
}
static void reload(void){
    if(loading(tab))web_load("",false);
    else web_load(tab->history[tab->index_now],false);
}
static void blur_address(void){
    if(tab->focus&&!tab->problem){
        COPY(tab->field,tab->history[tab->index_now]);
        tab->caret=strlen(tab->field);
    }
    tab->focus=tab->select_all=false;
}
static void select_bar(void){
    tab->find=false;tab->link=tab->control=0;tab->draft[0]=0;
    tab->focus=true;tab->select_all=!!*tab->field;tab->caret=strlen(tab->field);
}
static void go_scroll(int step){
    blur_address();
    int limit=tab->reply.phase==HTTP_IDLE?tab->extent:max(0,tab->extent-tab->visible);
    tab->scroll=clamp(tab->scroll+step,0,limit);dirty=true;
}
static void find_text(void){
    if(!tab->page||!tab->page->count)return;
    blur_address();tab->link=tab->control=0;
    tab->find=true;tab->find_all=!!*tab->query;
    tab->query_pos=strlen(tab->query);
}
static void focus_link(int direction){
    if(!tab->page){select_bar();return;}
    /* Traverse page order, collapsing all words in one anchor into a
     * single focus stop while preserving the position of form controls. */
    int items[READER_LINKS+FIELD_LIMIT],places[READER_LINKS+FIELD_LIMIT];
    int count=0,at=-1,previous=0;
    for(int i=0;i<tab->page->count;i++){
        Word *w=tab->page->words+i;
        int id=w->link;
        if(w->control&&web_field_active(tab->page,w->control))id=-w->control;
        if(!id||previous==id)continue;
        if(count>=COUNT(items))break;
        if(id==(tab->control?-tab->control:tab->link))at=count;
        previous=items[count]=id;places[count++]=w->y;
    }
    if(!count){select_bar();return;}
    blur_address();tab->find=false;
    at=at<0?(direction>0?0:count-1):(at+count+direction)%count;
    tab->control=tab->link=0;
    if(items[at]<0)web_field_focus(-items[at],false);
    else{tab->link=items[at];tab->scroll=places[at]+26-tab->visible/3;}
}
static void follow(int link,bool another){
    if(!tab->page||link<1||link>tab->page->nlinks)return;
    const char *url=tab->page->links[link];
    if(another)web_add(url);else web_load(url,true);
}
static void save(void){
    if(tab->file||tab->reply.streamed)web_keep_file();else save_article();
}
void web_event(Event e,Hit h){
    if(!tab)return;
    if(*tab->draft){
        bool shortcut=e.type==EV_KEY&&(e.mods&MOD_CTRL)&&
            (e.key==KEY_TAB||e.key==KEY_W||e.key==KEY_T||e.key==KEY_L||(e.key>=KEY_1&&e.key<=KEY_6));
        bool toolbar=e.type==EV_RELEASE&&e.button==1&&h.action>0&&h.action<WEB_FIELD;
        if(!shortcut&&!toolbar&&web_review_event(e,h))return;
        if(toolbar&&h.action!=TAB_SELECT&&h.action!=TAB_PLUS&&h.action!=TAB_CLOSE)tab->draft[0]=0;
    }
    if(e.type==EV_SCROLL){go_scroll(e.scroll*78);return;}
    if((e.type==EV_MOVE||e.type==EV_PRESS)&&h.action==SCROLL){
        int extent=tab->extent,visible=tab->visible;
        if(extent>visible){
            int hh=max(26,visible*visible/extent);
            tab->scroll=(int)((i64)clamp(e.y-h.r.y-hh/2,0,visible-hh)*(extent-visible)/max(1,visible-hh));dirty=true;
        }
        return;
    }
    if(e.type==EV_RELEASE&&e.button==1){
        dirty=true;
        if(h.action==TAB_PLUS){web_add("");return;}
        if(h.action==TAB_SELECT){web_select(h.index);return;}
        if(h.action==TAB_CLOSE){web_remove(h.index);return;}
        if(h.action!=GO&&h.action!=ADDRESS)blur_address();
        tab->control=0;
        switch(h.action){
            case WEB_FIELD:web_field_focus(h.index,true);break;
            case BACK:history_go(-1);break;
            case FORWARD:history_go(1);break;
            case HOME:web_load("",true);break;
            case ADDRESS:select_bar();break;
            case RELOAD:reload();break;
            case GO:web_load(tab->field,true);break;
            case SAVE:case KEEP:save();break;
            case PAUSE_DOWNLOAD:web_pause_file();break;
            case SHOW_FILE:
                if(node(tab->saved)&&file_revision[tab->saved]==tab->saved_version)
                    launch(APP_FILES,node(tab->saved)->parent);
                break;
            case STAR:bookmark(favorite());break;
            case LINK:follow(h.index,!!(e.mods&MOD_CTRL));break;
            case PICK:if(e.mods&MOD_CTRL)web_add(state.bookmarks[h.index]);else web_load(state.bookmarks[h.index],true);break;
            case REMOVE:bookmark(h.index);break;
            case PICTURES:web_pictures();break;
            case FIND:find_text();break;
            case FIND_UP:lookup(-1);break;
            case FIND_DOWN:lookup(1);break;
            case FIND_END:tab->find=false;break;
            case ETHERNET:settings_show(PREF_NETWORK);break;
        }
        return;
    }
    if(e.type!=EV_KEY)return;
    dirty=true;
    int k=e.key,dir=e.mods&MOD_SHIFT?-1:1;
    bool ctrl=e.mods&MOD_CTRL;
    if(ctrl&&k==KEY_T)web_add("");
    else if(ctrl&&k==KEY_W)web_remove(web_index());
    else if(ctrl&&k==KEY_TAB)web_select(web_index()+dir);
    else if(ctrl&&k>=KEY_1&&k<=KEY_6){if(k-KEY_1<web_count)web_select(k-KEY_1);}
    else if(ctrl&&k==KEY_L)select_bar();
    else if(ctrl&&k==KEY_V&&!tab->find&&!tab->focus&&!tab->control){
        select_bar();edit_line(e,tab->field,sizeof tab->field,&tab->caret,&tab->select_all);
    }
    else if(ctrl&&k==KEY_I)web_pictures();
    else if(ctrl&&k==KEY_F)find_text();
    else if(k==KEY_F5||(ctrl&&k==KEY_R))reload();
    else if(ctrl&&k==KEY_D)bookmark(favorite());
    else if(ctrl&&k==KEY_S)save();
    else if(k==KEY_BROWSER_BACK||k==KEY_BROWSER_FORWARD)history_go(k==KEY_BROWSER_BACK?-1:1);
    else if((e.mods&MOD_ALT)&&(k==KEY_LEFT||k==KEY_RIGHT))history_go(k==KEY_LEFT?-1:1);
    else if(k==KEY_F3){find_text();lookup(dir);}
    else if(tab->control&&web_field_key(e))return;
    else if(tab->find){
        if(k==KEY_ENTER)lookup(dir);
        else if(k==KEY_ESC)tab->find=false;
        else if(edit_line(e,tab->query,sizeof tab->query,&tab->query_pos,&tab->find_all))lookup(0);
    }else if(k==KEY_ESC){
        if(loading(tab))web_load("",false);
        else{COPY(tab->field,tab->history[tab->index_now]);tab->caret=strlen(tab->field);tab->focus=tab->select_all=false;tab->link=tab->control=0;}
    }else if(k==KEY_TAB)focus_link(dir);
    else if(k==KEY_ENTER&&tab->focus)web_load(tab->field,true);
    else if(k==KEY_SPACE&&!tab->focus&&!e.mods&&tab->reply.streamed)web_pause_file();
    else if(k==KEY_ENTER&&tab->reply.phase==HTTP_OFFER)web_keep_file();
    else if(k==KEY_ENTER&&tab->link)follow(tab->link,ctrl);
    else if(k==KEY_DOWN||k==KEY_UP)go_scroll(k==KEY_DOWN?52:-52);
    else if(k==KEY_PGDN||k==KEY_PGUP)go_scroll((k==KEY_PGDN?1:-1)*max(120,tab->visible-48));
    else if(!tab->focus&&(k==KEY_HOME||k==KEY_END))go_scroll(k==KEY_HOME?-tab->extent:tab->extent);
    else if(tab->focus)edit_line(e,tab->field,sizeof tab->field,&tab->caret,&tab->select_all);
    else if(k==KEY_BACKSPACE)history_go(-1);
    else if(ctrl&&k==KEY_C&&tab->page&&!tab->problem){
        int copied=article_text(tab->page,clipboard,sizeof(clipboard));clipboard_record();
        toast(S_COPY,copied<0||tab->page->shortened?"Metnin panoya sığan kısmı kopyalandı.":"Metin panoya kopyalandı.");
    }else if(e.ch>=32&&!(e.mods&(MOD_CTRL|MOD_ALT|MOD_META))){
        select_bar();edit_line(e,tab->field,sizeof tab->field,&tab->caret,&tab->select_all);
    }
}
