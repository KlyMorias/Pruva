#pragma once
#include "network.h"
#include "io.h"
#include "platform.h"
#include "pci.h"
typedef struct {
    bool (*init)(Pci *);
    bool (*transmit)(const void *,int);
    int (*receive)(void *);
    bool (*link)(void);
} Adapter;
extern const Adapter intel_e1000,realtek_8139,virtio_net;
