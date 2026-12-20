#pragma once
#include "base.h"
enum { ETH_DHCP, ETH_MANUAL, ETH_OFF };
enum { IP_LOCAL, IP_MASK, IP_ROUTER, IP_RESOLVER, IP_FIELDS };
typedef struct { u8 mode,octets[IP_FIELDS][4]; } EthernetConfig;
_Static_assert(sizeof(EthernetConfig)==17,"IPv4 settings ABI");
const char *ipv4_validate(const EthernetConfig *cfg);
const char *ipv4_parse(EthernetConfig *cfg,const char fields[IP_FIELDS][16]);
void ipv4_strings(const EthernetConfig *cfg,char fields[IP_FIELDS][16]);
