#include "nic.h"
static const Adapter *nic;
bool nic_init(void){
    const Adapter *supported[]={&intel_e1000,&virtio_net,&realtek_8139};
    for(int kind=0;kind<COUNT(supported);kind++)for(int i=0;i<pci_count;i++){
        Pci *d=pci+i;
        if(d->cl!=2||d->sub)continue;
        if(supported[kind]->init(d)){nic=supported[kind];return true;}
    }
    return false;
}
bool nic_link(void){return nic&&nic->link();}
bool nic_transmit(const void *p,int n){return nic&&nic->transmit(p,n);}
int nic_receive(void *p){return nic?nic->receive(p):0;}
