#ifndef PRUVA_IO_H
#define PRUVA_IO_H
#include "base.h"
static inline void out8(u16 port,u8 v){__asm__ volatile("outb %0,%1"::"a"(v),"Nd"(port));}
static inline void out16(u16 port,u16 v){__asm__ volatile("outw %0,%1"::"a"(v),"Nd"(port));}
static inline void out32(u16 port,u32 v){__asm__ volatile("outl %0,%1"::"a"(v),"Nd"(port));}
static inline u8 in8(u16 port){u8 v;__asm__ volatile("inb %1,%0":"=a"(v):"Nd"(port));return v;}
static inline u16 in16(u16 port){u16 v;__asm__ volatile("inw %1,%0":"=a"(v):"Nd"(port));return v;}
static inline u32 in32(u16 port){u32 v;__asm__ volatile("inl %1,%0":"=a"(v):"Nd"(port));return v;}
static inline void relax(void){__asm__ volatile("pause" ::: "memory");}
static inline void barrier(void){__asm__ volatile("mfence" ::: "memory");}
static inline u64 tsc(void){u32 a,d;__asm__ volatile("rdtsc":"=a"(a),"=d"(d));return (u64)d<<32|a;}
static inline void cpuid(u32 leaf,u32 sub,u32 out[4]){
    __asm__ volatile("cpuid":"=a"(out[0]),"=b"(out[1]),"=c"(out[2]),"=d"(out[3]):"a"(leaf),"c"(sub));
}
static inline u64 msr_read(u32 n){u32 a,d;__asm__ volatile("rdmsr":"=a"(a),"=d"(d):"c"(n));return (u64)d<<32|a;}
static inline void msr_write(u32 n,u64 v){__asm__ volatile("wrmsr"::"c"(n),"a"((u32)v),"d"((u32)(v>>32)):"memory");}
#endif
