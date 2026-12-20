#pragma once
#include "base.h"
#define PRUVA_SUPERVISOR
#include "pruva.h"
#undef PRUVA_SUPERVISOR

/* Structural checks only. PVA1 files are executable machine code, not
 * signed containers. Always ask before loading an external program. */
static inline bool pva_header(const void *data,size_t n,PvaHeader *out){
    PvaHeader h;
    if(!data||n<sizeof h||n>PVA_INPUT)return false;
    memcpy(&h,data,sizeof h);
    if(h.magic!=PVA_MAGIC||h.abi!=PVA_ABI||h.start<sizeof h||h.start>=n||
       h.start>=PVA_DATA||h.extent<n||h.extent>PVA_INPUT)return false;
    if(out)*out=h;
    return true;
}
