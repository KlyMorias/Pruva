#pragma once
#include "base.h"

typedef struct {
    bool available,link,connected,disabled;
    unsigned revision;
    char device[32],ip[16],gateway[16],dns[16],mask[16];
    u8 mac[6];
    u64 tx,rx;
} Network;
extern Network net;

void network_init(void);
void network_poll(void);
void network_refresh(void);
bool net_entropy(void *dst,int bytes);
bool nic_init(void);
bool nic_transmit(const void *frame,int bytes);
int nic_receive(void *frame);
bool nic_link(void);
