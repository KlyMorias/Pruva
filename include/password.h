#pragma once
#include "fs.h"

/* Online password change for an authenticated PruvaFS 2 session. */
enum PasswordPhase { PW_IDLE,PW_COPY,PW_COMMIT,PW_DONE,PW_MIRROR,PW_ABORTED,PW_RESTART };
typedef struct {
    enum PasswordPhase phase;
    u32 percent;
    const char *error;
} PasswordProgress;
extern PasswordProgress password;
bool password_begin(const VaultKey *old,const VaultKey *replacement,bool confirmed);
bool password_cancel(void);
void password_step(void);
