#include "io.h"
#include "format.h"
static bool serial;
void serial_init(void){
    out8(0x3f9,0);out8(0x3fb,0x80);out8(0x3f8,1);out8(0x3f9,0);
    out8(0x3fb,3);out8(0x3fa,0xc7);out8(0x3fc,0x0b);
    serial=in8(0x3fd)!=255;
}
void logf_(const char *f,...) {
    if(!serial)return;
    char buf[512];va_list va;va_start(va,f);vfmt(buf,sizeof buf,f,va);va_end(va);
    for(char *s=buf;*s;s++){int n=20000;while(!(in8(0x3fd)&32)&&--n)relax();if(!n){serial=false;break;}out8(0x3f8,*s);}
}
NORETURN void panic(const char *s){logf_("PANIC %s\n",s);for(;;)__asm__ volatile("cli; hlt");}
