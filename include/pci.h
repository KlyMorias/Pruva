#ifndef PRUVA_PCI_H
#define PRUVA_PCI_H
#include "base.h"
typedef struct {
    u8 bus,slot,func,irq,cl,sub,pi,rev;
    u16 vendor,device;
    u32 addr;
    u64 bar[6]; /* MMIO address or I/O port with bit zero set */
} Pci;
extern Pci pci[192];
extern int pci_count;
void pci_scan(void);
u32 pci_read(Pci *dev,int off);
void pci_write(Pci *dev,int off,u32 v);
void pci_enable(Pci *dev,bool use_io);
#endif
