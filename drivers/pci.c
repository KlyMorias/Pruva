#include "io.h"
#include "pci.h"
Pci pci[192];
int pci_count;
static bool seen[256];
u32 pci_read(Pci *d,int off){out32(0xcf8,d->addr|(off&252));return in32(0xcfc);}
void pci_write(Pci *d,int off,u32 v){out32(0xcf8,d->addr|(off&252));out32(0xcfc,v);}
void pci_enable(Pci *d,bool io){
    out32(0xcf8,d->addr|4);u16 cmd=in16(0xcfc);
    out16(0xcfc,cmd|6|(io?1:0)|0x400);
}
static void scan_bus(u8 bus){
    if(seen[bus])return;
    seen[bus]=true;
    for(int slot=0;slot<32;slot++){
        int count=1;
        for(int fn=0;fn<count;fn++){
            Pci d={.bus=bus,.slot=slot,.func=fn,.addr=0x80000000u|(u32)bus<<16|(u32)slot<<11|(u32)fn<<8};
            u32 id=pci_read(&d,0);
            if((id&0xffff)==0xffff||!id)continue;
            u32 hdr=pci_read(&d,12)>>16;
            if(!fn&&(hdr&128))count=8;
            u32 code=pci_read(&d,8);
            d.cl=code>>24;d.sub=code>>16;d.pi=code>>8;d.rev=code;
            d.vendor=id;d.device=id>>16;d.irq=pci_read(&d,0x3c);
            int bars=(hdr&127)==0?6:2;
            for(int b=0;b<bars;b++){
                u32 val=pci_read(&d,0x10+b*4);
                if(!val||val==0xffffffff)continue;
                if(val&1)d.bar[b]=(val&~3u)|1;
                else{
                    d.bar[b]=val&~15u;
                    if((val&6)==4&&b+1<bars){d.bar[b]|=(u64)pci_read(&d,0x14+b*4)<<32;b++;}
                }
            }
            if(pci_count<COUNT(pci))pci[pci_count++]=d;
            if(d.cl==6&&d.sub==4)scan_bus(pci_read(&d,24)>>8);
        }
    }
}
void pci_scan(void){
    scan_bus(0);logf_("PCI: %d functions\n",pci_count);
}
