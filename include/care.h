#pragma once
#include "fs.h"

/* A report is a snapshot for one mounted, fully saved profile. Counts do
 * not include the EFI system, other profiles or the shared FAT volume. */
typedef struct {
    u64 capacity,used,retained,available,largest,after,relocate;
    unsigned items,files,shared,moves;
    bool repair;
} StoreSpace;

enum CarePhase {
    CARE_IDLE,CARE_ROOT,CARE_VERIFY,CARE_REFRESH,CARE_MOVE,CARE_PUBLISH,CARE_DONE,CARE_ERROR
};
typedef struct {
    enum CarePhase phase;
    bool pack;
    unsigned percent,verified,moved;
    int current;
    const char *error;
} CareStatus;
extern CareStatus care;
bool care_space(StoreSpace *report);
bool care_begin(bool pack,bool confirmed);
void care_step(void);
void care_cancel(void);
bool care_running(void);
