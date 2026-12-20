/* RDRAND is the only entropy source currently available. Fail closed
 * if the CPU or hypervisor does not advertise or supply it. */
#include "io.h"
#include "vault.h"
bool hardware_entropy(void *dst,int bytes){
    u32 features[4];cpuid(1,0,features);
    if(!(features[2]&(1<<30))||!dst||bytes<0)return false;
    static u64 last;
    u8 *p=dst;
    while(bytes>0){
        u64 x=0;u8 ok=0;
        for(int i=0;i<10&&!ok;i++){
            __asm__ volatile("rdrand %0; setc %1":"=&r"(x),"=qm"(ok)::"cc");
            if(x==0||x==~0ull||x==last)ok=0;
        }
        if(!ok)return false;
        last=x;
        int n=min(bytes,8);
        memcpy(p,&x,n);p+=n;bytes-=n;
    }
    return true;
}
