#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "firmware.h"
static void seal(u8 *t,u32 n){
    memcpy(t+4,&n,4);
    t[9]=0;
    int s=0;
    for(u32 i=0;i<n;i++)s+=t[i];
    t[9]=(u8)-s;
}
int main(void){
    u8 t[4096]={0};
    Acpi a={0};
    memcpy(t,"APIC",4);t[40]=1;
    const u8 entries[]={
         0,8,0,4,1,0,0,0,
         0,8,1,6,1,0,0,0,
         0,8,2,7,2,0,0,0,
         9,16,0,0,6,0,0,0,1,0,0,0,1,0,0,0,
         9,16,0,0,7,2,0,0,1,0,0,0,1,0,0,0,
         99,2
    };
    memcpy(t+44,entries,sizeof entries);
    u32 n=44+sizeof entries;
    seal(t,n);
    assert(acpi_topology(&a,t,n)&&a.legacy_pic&&a.count==3);
    assert(a.id[0]==4&&a.id[1]==6&&a.id[2]==519);
    t[n-1]=0;
    assert(!acpi_topology(&a,t,n));
    seal(t,n);assert(!acpi_topology(&a,t,n)&&a.count==3);
    for(int i=2;i<128;i++){t[n-1]=i;seal(t,n);assert(acpi_topology(&a,t,n)==(i==2));}
    for(int i=0;i<96;i++){
        u8 *p=t+44+i*8;
        memcpy(p,entries,8);p[3]=i;
    }
    seal(t,44+96*8);assert(acpi_topology(&a,t,44+96*8)&&a.count==64&&a.id[63]==63);
    u8 object[]={8,'\\','_','S','5','_',0x12,6,2,10,5,10,3};
    memcpy(t,"DSDT",4);memcpy(t+36,object,sizeof object);
    n=36+sizeof object;seal(t,n);
    assert(acpi_power(&a,t,n)&&a.s5a==5*1024&&a.s5b==3*1024);
    for(u32 i=36;i<n;i++){seal(t,i);assert(!acpi_power(&a,t,i));}
    for(int i=0;i<16000;i++){
        n=36+rand()%384;
        for(u32 j=36;j<n;j++)t[j]=rand();
        memcpy(t+36,object,min(n-36,7));
        memcpy(t,"DSDT",4);seal(t,n);
        acpi_power(&a,t,n);
        memcpy(t,"APIC",4);seal(t,n);
        acpi_topology(&a,t,n);
        assert(a.count<=64&&a.s5a<=7*1024&&a.s5b<=7*1024);
    }
    puts("ACPI: CPU list, x2APIC IDs, checksums, literal S5, malformed and truncated tables: PASS");
}
