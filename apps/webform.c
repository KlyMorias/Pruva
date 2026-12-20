/* Page controls are painted by Pusula. A distinct user gesture on the
 * browser's review screen is required to leave the current document. */
#include "pusula.h"

int web_field_height(int id){
    const WebField *w=tab->page->field+id;
    if(w->type==FIELD_NOTICE)return 34;
    if(!web_field_active(tab->page,id))return 0;
    return w->type==FIELD_CHECK||w->type==FIELD_RADIO?34:50;
}
static void text_field(Rect r,const WebField *w,bool focus){
    Rect old=clip;
    clip=intersect(clip,box(r.x+13,r.y,r.w-26,r.h));
    int pos=focus?twn(M15,w->value,tab->control_caret):0;
    int start=clip.x-max(0,pos-clip.w+2);
    if(focus&&tab->control_all&&*w->value)
        rounded(box(start,cy(r)-12,tw(M15,w->value),24),3,th.selected,255);
    text(start,cy(r),M15,*w->value?th.ink:th.faint,*w->value?w->value:w->label);
    if(focus&&!tab->control_all&&foreground()==APP_WEB&&!w->readonly)
        fill(box(start+pos,cy(r)-10,1,21),th.accent,255);
    clip=old;
}
void web_field_paint(int id,Rect r){
    const WebField *w=tab->page->field+id;
    const WebForm *form=tab->page->form+w->form;
    bool active=web_field_active(tab->page,id),focus=tab->control==id,hot=is_hot(WEB_FIELD,id);
    int x=r.x,y=cy(r);
    if(w->type==FIELD_NOTICE){
        bool ok=form->valid&&form->closed&&form->submit;
        symbol(ok?S_SEARCH:S_INFO,x,y-8,16,ok?th.accent:th.subtle);
        trunc_text(x+23,y,r.w-28,M13,th.subtle,ok?"Arama formu   ·   Göndermeden önce adresi görebilirsin.":"Bu form Pusula’da kullanılamıyor.");
        return;
    }
    if(!active)return;
    r=box(r.x,r.y+5,r.w,r.h-10);
    if(w->type==FIELD_SUBMIT){
        r.w=clamp(tw(B14,w->label)+53,116,r.w);
        rounded(r,12,th.accent,hot?225:255);
        symbol(S_ARROW,right(r)-30,y-8,16,th.on_accent);
        trunc_text(x+15,y,r.w-47,B14,th.on_accent,w->label);
        if(focus)focus_ring(r,12);
    }else if(w->type==FIELD_CHECK||w->type==FIELD_RADIO){
        Rect square=box(x+1,y-10,20,20);
        int radius=w->type==FIELD_CHECK?6:10;
        rounded(square,radius,w->checked?th.accent:th.field,255);
        border(square,radius,w->checked||hot?th.accent:th.line,255);
        if(focus)focus_ring(square,radius);
        if(w->checked){
            if(radius==10)rounded(inset(square,6),4,th.on_accent,255);
            else symbol(S_CHECK,square.x+3,y-7,14,th.on_accent);
        }
        trunc_text(x+32,y,r.w-35,M14,th.ink,w->label);
    }else{
        rounded(r,11,th.field,245);
        border(r,11,focus?th.accent:hot?th.faint:th.line,255);
        if(w->type==FIELD_SELECT&&w->options){
            const WebChoice *o=tab->page->choice+w->start+w->choice;
            int space=clamp(tw(M13,w->label)+27,60,r.w/3);
            trunc_text(x+13,y,space-20,M13,th.subtle,w->label);
            trunc_text(x+space,y,r.w-space-43,M15,th.ink,o->label);
            symbol(S_DOWN,right(r)-30,y-8,16,th.subtle);
        }else text_field(r,w,focus);
    }
    hit(r,WEB_FIELD,id);
}
static void submit(int index){
    int missing;
    int err=web_form_request(tab->page,&tab->reply.addr,index,tab->draft,&missing);
    if(err==FORM_REQUIRED){
        web_field_focus(missing,false);
        toast(S_INFO,"Önce zorunlu alanı doldur.");
    }else if(err==FORM_LENGTH)toast(S_WARNING,"Adres çok uzun. Arama metnini kısalt.");
    else if(err!=FORM_OK)toast(S_WARNING,"Bu form gönderilemez.");
    else{
        tab->review_offset=tab->review_max=0;
        logf_("Pusula: reviewing GET, origin checked\n");
    }
}
void web_field_focus(int id,bool activate){
    if(!web_field_active(tab->page,id))return;
    WebField *w=tab->page->field+id;
    tab->control=id;tab->link=0;tab->find=tab->focus=false;
    tab->control_caret=strlen(w->value);
    tab->control_all=!activate&&w->type==FIELD_TEXT&&!!*w->value;
    if(!activate){
        for(int i=0;i<tab->page->count;i++)if(tab->page->words[i].control==id){
            int y=tab->page->words[i].y+26;
            if(y-24<tab->scroll||y+26>tab->scroll+tab->visible)
                tab->scroll=max(0,y-tab->visible/3);
            break;
        }
    }else if(w->type==FIELD_SUBMIT)submit(id);
    else web_field_toggle(tab->page,id,1);
}
bool web_field_key(Event e){
    int id=tab->control;
    if(!id||!web_field_active(tab->page,id)||e.key==KEY_TAB||e.key==KEY_ESC)return false;
    WebField *w=tab->page->field+id;
    int k=e.key;
    if(k==KEY_ENTER){
        if(w->type==FIELD_CHECK||w->type==FIELD_RADIO)web_field_toggle(tab->page,id,1);
        else submit(id);
        return true;
    }
    if(w->type==FIELD_TEXT){
        if(w->readonly&&(e.mods&MOD_CTRL)&&k==KEY_C){COPY(clipboard,w->value);clipboard_record();}
        else if(!w->readonly&&edit_line(e,w->value,sizeof w->value,&tab->control_caret,&tab->control_all))return true;
    }else if(k==KEY_SPACE){
        if(w->type==FIELD_SUBMIT)submit(id);
        else web_field_toggle(tab->page,id,1);
        return true;
    }else if(w->type==FIELD_SELECT&&(k==KEY_LEFT||k==KEY_UP||k==KEY_DOWN||k==KEY_RIGHT)){
        web_field_toggle(tab->page,id,k==KEY_LEFT||k==KEY_UP?-1:1);
        return true;
    }
    return k!=KEY_PGUP&&k!=KEY_PGDN&&k!=KEY_UP&&k!=KEY_DOWN;
}
/* Show a readable summary and the complete canonical URL. Keep the full
 * URL visible through scrolling even when a field uses the maximum length. */
static int hex(char ch){
    if(ch>='0'&&ch<='9')return ch-'0';
    if(ch>='A'&&ch<='F')return ch-'A'+10;
    return -1;
}
static void decode_part(char *out,const char *s,const char *end){
    while(s<end){
        char c=*s++;
        if(c=='+')c=' ';
        else if(c=='%'&&end-s>=2&&hex(s[0])>=0&&hex(s[1])>=0){
            c=hex(s[0])*16+hex(s[1]);s+=2;
        }
        *out++=c;
    }
    *out=0;
}
static int review_lines(Rect r,bool draw){
    int y=0;
    const char *start=strchr(tab->draft,'?');
    if(start)for(const char *p=start+1;*p;){
        const char *end=p;
        while(*end&&*end!='&')end++;
        const char *equal=p;
        while(equal<end&&*equal!='=')equal++;
        if(draw){
            char name[URL_SIZE],value[URL_SIZE];
            decode_part(name,p,equal);decode_part(value,equal<end?equal+1:end,end);
            int split=min(155,r.w/3),at=r.y+12+y-tab->review_offset;
            trunc_text(r.x,at,split-15,M13,th.subtle,name);
            trunc_text(r.x+split,at,r.w-split-10,B14,th.ink,*value?value:"—");
        }
        y+=25;p=*end?end+1:end;
    }
    if(y){
        if(draw)fill(box(r.x,r.y+y+7-tab->review_offset,r.w,1),th.line,200);
        y+=17;
    }
    for(const char *p=tab->draft;*p;y+=22){
        char textline[192];
        int count=0,width=0;
        while(*p&&count<COUNT(textline)-1){
            int advance=twn(M14,p,1);
            if(count&&width+advance>r.w-14)break;
            width+=advance;textline[count++]=*p++;
        }
        textline[count]=0;
        if(draw)text(r.x,r.y+12+y-tab->review_offset,M14,th.ink,textline);
    }
    return y+3;
}
void web_review_paint(Rect r){
    int width=min(665,r.w-64),x=cx(r)-width/2;
    int y=r.y+31,by=bottom(r)-59;
    bool secure=tab->reply.addr.secure;
    symbol(secure?S_LOCK:S_WARNING,x,y-12,24,secure?th.good:th.bad);
    text(x+34,y,B20,th.ink,"Gönderilecek adres");
    trunc_text(x,y+31,width,M14,th.subtle,secure?
         "GET isteği adres çubuğunda ve sekmenin geçmişinde görünür.":
         "Şifresiz HTTP bağlantısı. Kişisel bilgi veya parola gönderme.");
    Rect area=box(x,y+55,width,by-y-74);
    rounded(area,15,th.field,255);border(area,15,th.line,220);
    Rect content=inset(area,12);
    content.w-=7;
    int extent=review_lines(content,false);
    tab->review_max=max(0,extent-content.h);
    tab->review_offset=clamp(tab->review_offset,0,tab->review_max);
    Rect old=clip;clip=intersect(old,content);review_lines(content,true);clip=old;
    if(tab->review_max){
        int size=max(12,content.h*content.h/extent);
        rounded(box(right(content)+4,content.y+(content.h-size)*tab->review_offset/tab->review_max,5,size),2,th.faint,215);
    }
    btn(box(x,by,120,38),WEB_REVIEW_BACK,0,"Geri dön",S_LEFT,false,false);
    btn(box(x+width-155,by,155,38),WEB_REVIEW_SEND,0,"Gönder",S_ARROW,true,false);
    endtext(x+width-174,by+19,M13,th.subtle,"Ctrl + Enter");
}
bool web_review_event(Event e,Hit h){
    if(!*tab->draft)return false;
    dirty=true;
    if(e.type==EV_SCROLL)tab->review_offset+=e.scroll*44;
    if(e.type==EV_KEY){
        if(e.key==KEY_ESC)tab->draft[0]=0;
        else if(e.key==KEY_ENTER&&(e.mods&MOD_CTRL))web_load(tab->draft,true);
        else if(e.key==KEY_DOWN||e.key==KEY_PGDN)tab->review_offset+=44;
        else if(e.key==KEY_UP||e.key==KEY_PGUP)tab->review_offset-=44;
        else if(e.key==KEY_HOME)tab->review_offset=0;
        else if(e.key==KEY_END)tab->review_offset=tab->review_max;
    }else if(e.type==EV_RELEASE&&e.button==1){
        if(h.action==WEB_REVIEW_BACK)tab->draft[0]=0;
        else if(h.action==WEB_REVIEW_SEND)web_load(tab->draft,true);
    }
    return true;
}
