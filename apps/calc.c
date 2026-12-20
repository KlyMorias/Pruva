#include "apps.h"
static char input[40]="0",topline[100];
static double left;
static int op;
static bool clear_next,failed;
enum {AC=10,NEG,PCT,DIV,MUL,SUB,ADD,DOT,EQUAL,ERASE};
static const char *names[]={"0","1","2","3","4","5","6","7","8","9","AC","±","%","÷","×","−","+",",","=","⌫"};
static double number(void){
    const char *s=input;bool neg=*s=='-';if(neg)s++;
    double v=0,decimal=1;
    for(;*s;s++){
        if(*s==','){decimal=10;continue;}
        if(*s<'0'||*s>'9')break;
        if(decimal==1)v=v*10+*s-'0';
        else{v+=(*s-'0')/decimal;decimal*=10;}
    }
    return neg?-v:v;
}
static bool display(double value){
    bool neg=value<0;if(neg)value=-value;
    if(!(value<1.0e14)){failed=true;COPY(input,"Sınır aşıldı");return false;}
    u64 integer=value,fraction=(u64)((value-integer)*1000000000.0+.5);
    if(fraction==1000000000){fraction=0;integer++;}
    FMT(input,"%s%lu,%09lu",neg&&(integer||fraction)?"-":"",integer,fraction);
    int n=strlen(input);while(n&&input[n-1]=='0')input[--n]=0;if(n&&input[n-1]==',')input[n-1]=0;
    return true;
}
static bool operate(double value){
    switch(op){
        case ADD:left+=value;break;case SUB:left-=value;break;case MUL:left*=value;break;
        case DIV:
            if(!value){failed=true;COPY(input,"Sıfıra bölünemez");return false;}
            left/=value;break;
        default:left=value;break;
    }
    return display(left);
}
static void reset(void){left=0;op=0;clear_next=failed=false;COPY(input,"0");*topline=0;}
static void press(int k){
    dirty=true;
    if(failed||k==AC){reset();if(k>=10)return;}
    if(k<=9||k==DOT){
        if(clear_next){COPY(input,"0");clear_next=false;if(!op)*topline=0;}
        if(strlen(input)>14)return;
        if(k==DOT){if(!strchr(input,','))CAT(input,",");return;}
        if(!strcmp(input,"0"))*input=0;
        CAT(input,names[k]);return;
    }
    if(k==ERASE){
        if(clear_next){reset();return;}
        int n=strlen(input);if(n>1)input[n-1]=0;
        if(n<=1||!strcmp(input,"-"))COPY(input,"0");
        return;
    }
    if(k==NEG){display(-number());return;}
    if(k==PCT){display((op==ADD||op==SUB?left:1)*number()/100);clear_next=false;return;}
    if(k==EQUAL){
        if(!op)return;
        char last[64];COPY(last,input);CAT(topline," ");CAT(topline,last);CAT(topline," =");
        if(operate(number())){op=0;clear_next=true;logf_("Calculator: result %s\n",input);}
        return;
    }
    if(!clear_next||!op){if(!operate(number()))return;}
    op=k;clear_next=true;FMT(topline,"%s %s",input,names[k]);
}
void calc_begin(int arg){(void)arg;reset();}
void calc_draw(Rect r){
    int x=r.x+17,w=r.w-34,step=(r.h-117)/5,cols=(w+8)/4;
    int y=bottom(r)-19-step*5;
    endtext(x+w-7,y-75,M16,th.subtle,topline);
    int f=H36;while(tw(f,input)>w-12&&f>H20)f--;
    endtext(x+w-7,y-35,f,failed?th.bad:th.ink,input);
    static const int keys[20]={AC,NEG,PCT,DIV,7,8,9,MUL,4,5,6,SUB,1,2,3,ADD,0,ERASE,DOT,EQUAL};
    for(int i=0;i<20;i++){
        int k=keys[i];Rect b=box(x+(i%4)*cols,y+i/4*step,cols-8,step-8);
        bool operator=i%4==3,hot=is_hot(1,k);
        Color c=k==EQUAL?th.accent:operator?th.selected:i<3?th.hover:th.card;
        if(hot)c=mix(c,th.accent,53);
        rounded(b,14,c,255);
        if(k!=EQUAL)border(b,14,th.line,195);
        Color ink=k==EQUAL?WHITE:operator&&!th.dark?th.accent:th.ink;
        if(k==ERASE)symbol(S_BACK,cx(b)-11,cy(b)-11,22,ink);
        else center(cx(b),cy(b),k==AC?B17:B22,ink,names[k]);
        hit(b,1,k);
    }
}
void calc_event(Event e,Hit h){
    if(e.type==EV_RELEASE&&e.button==1&&h.action==1)press(h.index);
    if(e.type!=EV_KEY)return;
    if(e.mods&MOD_CTRL&&e.key==KEY_C){COPY(clipboard,input);clipboard_record();toast(S_COPY,"Sonuç kopyalandı");return;}
    if(e.ch>='0'&&e.ch<='9'){press(e.ch-'0');return;}
    if(e.key==KEY_BACKSPACE)press(ERASE);
    if(e.key==KEY_ESC||e.key==KEY_DELETE||e.key==KEY_C)press(AC);
    if(e.key==KEY_ENTER)press(EQUAL);
    switch(e.ch){
        case '+':press(ADD);break;case '-':press(SUB);break;case 'x':case '*':press(MUL);break;
        case '/':press(DIV);break;case ',':case '.':press(DOT);break;case '%':press(PCT);break;
        case '=':press(EQUAL);break;
    }
}
