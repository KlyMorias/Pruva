#pragma once
#include "pci.h"
#include "platform.h"
#include "io.h"

/* Virtio 1.x PCI transport. No packed-ring, MSI-X or IOMMU negotiation. */
enum { VQ_NEXT=1, VQ_WRITE=2, VQ_MAX=128 };
typedef struct {
    u32 device_select,device_features,driver_select,driver_features;
    u16 msix,queues;
    u8 status,generation;
    u16 select,size,vector,enabled,notify_at;
    u64 desc,avail,used;
} VirtCommon;
_Static_assert(offsetof(VirtCommon,desc)==32,"virtio common config");
typedef struct {
    volatile VirtCommon *cfg;
    volatile u8 *device,*notify;
    u32 device_size,notify_size,multiplier,features;
    bool failed;
} VirtDevice;
typedef struct {u64 addr;u32 len;u16 flags,next;} VirtDesc;
typedef struct {u32 id,len;} VirtUsed;
typedef struct {
    volatile VirtDesc *desc;
    volatile u16 *available;
    volatile u16 *done;
    volatile VirtUsed *used;
    volatile u16 *notify;
    u16 id,len,head,tail;
} VirtQueue;
bool virt_start(Pci *p,VirtDevice *v,u32 required,u32 optional,int device_min);
bool virt_queue(VirtDevice *v,VirtQueue *q,u16 id,u16 limit);
bool virt_ready(VirtDevice *v);
void virt_disable(VirtDevice *v);
void virt_offer(VirtQueue *q,u16 first);
void virt_kick(VirtQueue *q);
int virt_receive(VirtDevice *v,VirtQueue *q,VirtUsed *used);
