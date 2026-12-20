#include "desktop.h"
#include "picker.h"
static char title[112],caption[256],line[112],button[56],reason[120];
static int context,pos;
static bool select_all,editable;
static Submit callback;
bool modal_open;
bool edit_line(Event e,char *s,int cap,int *at,bool *all){
    if(e.type!=EV_KEY)return false;
    int n=strlen(s);*at=clamp(*at,0,n);
    if((e.mods&MOD_CTRL)&&e.key==KEY_A){*all=true;*at=n;return true;}
    if((e.mods&MOD_CTRL)&&(e.key==KEY_C||e.key==KEY_X)){
        COPY(clipboard,s);clipboard_record();
        if(e.key==KEY_X){*s=0;*at=0;*all=false;}
        return true;
    }
    if(e.key==KEY_BACKSPACE||e.key==KEY_DELETE){
        if(*all){*s=0;*at=0;}
        else if(e.key==KEY_BACKSPACE&&*at>0){
            int prev=prev_char(s,*at);memmove(s+prev,s+*at,n-*at+1);*at=prev;
        }else if(e.key==KEY_DELETE&&*at<n){
            int next=next_char(s,*at);memmove(s+*at,s+next,n-next+1);
        }
        *all=false;return true;
    }
    if(e.key==KEY_LEFT||e.key==KEY_RIGHT||e.key==KEY_HOME||e.key==KEY_END){
        if(e.key==KEY_LEFT)*at=prev_char(s,*at);
        if(e.key==KEY_RIGHT)*at=next_char(s,*at);
        if(e.key==KEY_HOME)*at=0;
        if(e.key==KEY_END)*at=n;
        *all=false;return true;
    }
    char tmp[8]={0};const char *data=tmp;
    if(e.key==KEY_V&&(e.mods&MOD_CTRL))data=clipboard;
    else if(e.ch>=32&&!(e.mods&(MOD_CTRL|MOD_ALT|MOD_META)))utf8_write(tmp,e.ch);
    else return false;
    if(*all){*s=0;n=0;*at=0;*all=false;}
    int len=0;
    while(data[len]&&(u8)data[len]>=32&&len+n<cap-1)len++;
    if(data[len])while(len&&((u8)data[len]&192)==128)len--;
    memmove(s+*at+len,s+*at,n-*at+1);memcpy(s+*at,data,len);*at+=len;
    return true;
}
void prompt(const char *t,const char *c,const char *old,const char *b,int can,Submit cb){
    COPY(title,t);COPY(caption,c);COPY(button,b);COPY(line,old?old:"");
    editable=old!=NULL;pos=strlen(line);select_all=pos>0;
    context=can;callback=cb;*reason=0;modal_open=true;dirty=true;
    set_popup(POP_CLOSED);
}
void confirm_action(const char *t,const char *c,const char *b,int a,Submit cb){prompt(t,c,NULL,b,a,cb);}
void modal_error(const char *s){COPY(reason,s);dirty=true;}
void draw_prompt(void){
    if(picker_active()){picker_draw();return;}
    owner=OWNER_MODAL;fill(SCREEN,0x061126,89);hit(SCREEN,ACTION_BODY,0);
    int height=editable?262:220;
    Rect d=box(sw/2-238,(sh-height)/2,476,height);
    panel(d,22,true);int x=d.x+28,y=d.y;
    text(x,y+38,B21,th.ink,title);
    paragraph(x,y+78,d.w-56,R15,th.subtle,21,caption);
    if(editable){
        Rect r=box(x,y+115,d.w-56,43);card(r,10);
        border(r,10,th.accent,255);
        clip=inset(r,7);
        int caret=twn(M15,line,pos);
        int left=r.x+12-max(0,caret-r.w+26);
        if(select_all)rounded(box(left-1,cy(r)-12,tw(M15,line)+3,25),3,th.accent,65);
        text(left,cy(r),M15,th.ink,line);
        if(!select_all)fill(box(left+caret,cy(r)-9,2,19),th.accent,255);
        clip=SCREEN;hit(r,3,0);
    }
    if(*reason)trunc_text(x,bottom(d)-84,d.w-56,M13,th.bad,reason);
    int w=max(114,tw(B14,button)+36);
    btn(box(right(d)-w-149,bottom(d)-63,110,40),1,0,"Vazgeç",0,false,false);
    btn(box(right(d)-w-28,bottom(d)-63,w,40),2,0,button,0,true,editable&&!line[0]);
}
void prompt_input(Event e,Hit h){
    if(picker_active()){picker_input(e,h);return;}
    int cmd=0;
    if(e.type==EV_KEY){
        if(e.key==KEY_ESC)cmd=1;
        else if(e.key==KEY_ENTER)cmd=2;
        else if(editable&&edit_line(e,line,sizeof line,&pos,&select_all)){*reason=0;dirty=true;}
    }
    if(e.type==EV_RELEASE&&e.button==1&&h.owner==OWNER_MODAL)cmd=h.action;
    if(cmd==3){select_all=false;pos=strlen(line);dirty=true;}
    if(cmd==1){modal_open=false;dirty=true;return;}
    if(cmd==2&&(!editable||*line)){
        modal_open=false;dirty=true;
        if(callback&&!callback(context,line))modal_open=true;
    }
}
