#pragma once
#include "exchange.h"

enum BackupPhase {
    BK_IDLE,BK_DERIVE,BK_EXPORT,BK_VERIFY,BK_READY,BK_IMPORT,BK_SAVED,BK_RESTORED,BK_ERROR
};
typedef struct {
    enum BackupPhase phase;
    u32 bytes,percent,files,folders,events;
    u64 contents;
    bool exporting,encrypted;
    char name[FS_NAME];
    Date created;
    const char *error;
} BackupInfo;
extern BackupInfo backup;
bool backup_export(const char *passphrase);
bool backup_open(Fat *disk,const FatItem *file,const char *passphrase);
bool backup_restore(bool confirmed);
void backup_step(void);
void backup_cancel(void);
