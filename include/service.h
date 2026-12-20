#ifndef PRUVA_SERVICE_H
#define PRUVA_SERVICE_H
#include "storage.h"

/* Two fixed-size boot files. No operation here is allowed to change a
 * partition map, a user file, the boot loaders, FATs or directory entries. */
enum ServicePhase { SRV_IDLE,SRV_CHECK,SRV_READY,SRV_WRITE,SRV_VERIFY,SRV_DONE,SRV_ERROR };
enum ServiceAction { REPAIR_COPY=1, INSTALL_UPDATE=2, ROLL_BACK=4 };
typedef struct {
    enum ServicePhase phase;
    int index,percent;
    unsigned actions,operation;
    bool checked[2],good[2],loader_match,same,online;
    u32 build[2];
    const char *error;
} Service;
extern Service service;
bool service_present(int index);
bool service_scan(int index);
bool service_start(unsigned action,bool confirmed);
void service_step(void);
bool service_close(void);
bool service_writing(void);
#endif
