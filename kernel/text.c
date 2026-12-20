#include "input.h"
int utf8_write(char *d,u32 c){
    if(c<128){d[0]=c;return 1;}
    if(c<2048){d[0]=192|(c>>6);d[1]=128|(c&63);return 2;}
    if(c<=0xffff){d[0]=224|(c>>12);d[1]=128|((c>>6)&63);d[2]=128|(c&63);return 3;}
    d[0]=240|(c>>18);d[1]=128|((c>>12)&63);d[2]=128|((c>>6)&63);d[3]=128|(c&63);return 4;
}
u32 utf8_next(const char **s){
    const u8 *p=(const u8*)*s;u8 b=*p;
    if(!b)return 0;
    *s=(const char*)(++p);
    if(b<128)return b;
    if(b<194||b>244)return 0xfffd;
    int n=b<224?1:b<240?2:3;
    u32 c=b&(0x7f>>(n+1));
    for(int i=0;i<n;i++){if((p[i]&192)!=128)return 0xfffd;c=c<<6|(p[i]&63);}
    *s+=n;
    if((n==2&&c<2048)||(n==3&&c<65536)||(c>=0xd800&&c<=0xdfff)||c>0x10ffff)return 0xfffd;
    return c;
}
int prev_char(const char *s,int p){if(p<=0)return 0;p--;while(p&&((u8)s[p]&192)==128)p--;return p;}
int next_char(const char *s,int p){if(!s[p])return p;p++;while(((u8)s[p]&192)==128)p++;return p;}
u32 lower_ch(u32 c){
    if(c>='A'&&c<='Z')return c+32;
    switch(c){
        case 304: case 305: return 'i';
        case 199: return 231;
        case 214: return 246;
        case 220: return 252;
        case 286: return 287;
        case 350: return 351;
        default:return c;
    }
}
static u32 plain(u32 c){
    switch((c=lower_ch(c))){case 231:return 'c';case 246:return 'o';case 252:return 'u';case 287:return 'g';case 351:return 's';default:return c;}
}
bool search_match(const char *s,const char *term){
    if(!*term)return true;
    while(*s){
        const char *q=s,*p=term;
        while(*q&&*p){
            if(plain(utf8_next(&q))!=plain(utf8_next(&p)))break;
            if(!*p)return true;
        }
        utf8_next(&s);
    }
    return false;
}
u32 key_char(int k,int mods,bool caps,bool us){
    bool shift=mods&MOD_SHIFT,upper=shift!=caps;
    if(mods&MOD_ALTGR){
        switch(k){
            case KEY_Q:return '@';case KEY_E:return 8364;case KEY_T:return 8378;
            case KEY_2:return 163;case KEY_3:return '#';case KEY_4:return '$';case KEY_7:return '{';case KEY_8:return '[';
            case KEY_9:return ']';case KEY_0:return '}';case KEY_MINUS:return 92;case KEY_EQUAL:return '|';
            case KEY_RBRACKET:return '~';case KEY_BACKSLASH:return 96;case KEY_I:return 'i';
        }
    }
    if(k>=KEY_A&&k<=KEY_Z){
        if(k==KEY_I&&!us)return upper?'I':305;
        return (upper?'A':'a')+k-KEY_A;
    }
    if(k>=KEY_1&&k<=KEY_0){
        if(!shift)return "1234567890"[k-KEY_1];
        if(us)return "!@#$%^&*()"[k-KEY_1];
        return "!'^+%&/()="[k-KEY_1];
    }
    if(k==KEY_SPACE)return ' ';
    if(k>=89&&k<=98)return "1234567890"[k-89];
    if(k>=84&&k<=87)return "/*-+"[k-84];
    if(k==99)return '.';
    if(k==100)return shift?'>':'<';
    if(k<45||k>56)return 0;
    if(us)return (shift?"_+{}||:\"~<>?":"-=[]\\\\;'\x60,./")[k-45];
    static const u16 tr[2][12]={
        {'*','-',287,252,',',',',351,'i','"',246,231,'.'},
        {'?','_',286,220,';',';',350,304,233,214,199,':'}
    };
    if(k==47||k==48||k==51||k==52||k==54||k==55)shift=upper;
    return tr[shift][k-45];
}

bool name_suffix(const char *s,const char *ext){
    int i=strlen(s),n=strlen(ext);
    if(i<=n)return false;
    for(int j=0;j<n;j++)if(lower_ch((u8)s[i-n+j])!=(u8)ext[j])return false;
    return true;
}
