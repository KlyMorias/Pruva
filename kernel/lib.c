#include "base.h"
#ifndef HOSTED
void *memcpy(void *dst,const void *src,size_t n){
    void *d=dst;size_t q=n>>3;
    __asm__ volatile("rep movsq":"+D"(d),"+S"(src),"+c"(q)::"memory");
    q=n&7;__asm__ volatile("rep movsb":"+D"(d),"+S"(src),"+c"(q)::"memory");
    return dst;
}
void *memset(void *dst,int v,size_t n) {
    void *d=dst;size_t q=n>>3;u64 a=(u8)v*0x101010101010101ull;
    __asm__ volatile("rep stosq":"+D"(d),"+c"(q):"a"(a):"memory");
    q=n&7;__asm__ volatile("rep stosb":"+D"(d),"+c"(q):"a"(a):"memory");return dst;
}
void *memmove(void *dst,const void *src,size_t n){
    u8 *d=dst;const u8 *s=src;
    if(d<=s||d>=s+n)return memcpy(dst,src,n);
    while(n){n--;d[n]=s[n];}return dst;
}
int memcmp(const void *a,const void *b,size_t n){
    const u8 *x=a,*y=b;for(size_t i=0;i<n;i++)if(x[i]!=y[i])return x[i]-y[i];return 0;
}
size_t strlen(const char *s){size_t n=0;while(s[n])n++;return n;}
int strcmp(const char *a,const char *b){while(*a&&*a==*b){a++;b++;}return (u8)*a-(u8)*b;}
int strncmp(const char *a,const char *b,size_t n){
    for(size_t i=0;i<n;i++){if(!a[i]||a[i]!=b[i])return (u8)a[i]-(u8)b[i];}return 0;
}
char *strchr(const char *s,int x){for(;;s++){if(*s==(char)x)return (char*)s;if(!*s)return NULL;}}
char *strrchr(const char *s,int x){char *r=NULL;for(;;s++){if(*s==(char)x)r=(char*)s;if(!*s)return r;}}
char *strstr(const char *s,const char *q){size_t n=strlen(q);if(!n)return (char*)s;for(;*s;s++)if(!strncmp(s,q,n))return (char*)s;return NULL;}
#endif
void strcopy(char *d,const char *s,int n){
    if(n<=0)return;
    int i=0;while(i<n-1&&s[i]){d[i]=s[i];i++;}
    if(s[i])while(i&&((u8)s[i]&0xc0)==0x80)i--;
    d[i]=0;
}
void stradd(char *d,const char *s,int n){int l=strlen(d);if(l<n)strcopy(d+l,s,n-l);}
int parse_int(const char *s){int v=0,sg=1;if(*s=='-'){sg=-1;s++;}while(*s>='0'&&*s<='9'&&v<100000000)v=v*10+*s++-'0';return v*sg;}
int vfmt(char *to,int cap,const char *f,va_list va){
    int n=0;
    #define PUSH(x) do{char ch_=(x);if(n<cap-1)to[n++]=ch_;}while(0)
    while(*f && n<cap-1) {
        if(*f!='%'){PUSH(*f++);continue;}
        f++;char pad=' ';int width=0,len=0;
        if(*f=='0'){pad='0';f++;}
        while(*f>='0'&&*f<='9')width=width*10+*f++-'0';
        while(*f=='l'||*f=='z'){f++;len++;}
        if(!*f)break;
        char t=*f++;
        if(t=='s'){const char *s=va_arg(va,const char*);if(!s)s="";while(*s && n<cap-1)PUSH(*s++);continue;}
        if(t=='%'){PUSH('%');continue;}
        if(t=='c'){PUSH((char)va_arg(va,int));continue;}
        u64 v;bool neg=false;
        if(t=='d'||t=='i'){
            i64 i=len?va_arg(va,i64):va_arg(va,int);neg=i<0;v=neg?0-(u64)i:(u64)i;
        }else if(t=='p')v=(u64)va_arg(va,void*);
        else v=len?va_arg(va,u64):va_arg(va,u32);
        u32 base=(t=='x'||t=='p'||t=='X')?16:10;
        char buf[32];int k=0;const char *digits=t=='X'?"0123456789ABCDEF":"0123456789abcdef";
        do{buf[k++]=digits[v%base];v/=base;}while(v);
        if(neg)PUSH('-');
        for(int j=k;j<width&&n<cap-1;j++)PUSH(pad);
        while(k)PUSH(buf[--k]);
    }
    if(cap>0)to[n]=0;
    #undef PUSH
    return n;
}
int fmt(char *to,int cap,const char *f,...) {
    va_list va;va_start(va,f);int n=vfmt(to,cap,f,va);va_end(va);return n;
}
