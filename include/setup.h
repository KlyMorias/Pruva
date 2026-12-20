#ifndef PRUVA_SETUP_H
#define PRUVA_SETUP_H
#include "fs.h"
#include "ui.h"
enum { MODE_WELCOME,MODE_SETUP,MODE_DESKTOP,MODE_LOCKED,MODE_SERVICE,MODE_BACKUP,MODE_PROFILES,MODE_SECURITY,MODE_CARE };
extern int ui_mode;
void enter_desktop(void);
void open_setup(void);
void care_open(void);
void care_view_tick(void);
void care_draw(void);
void care_input(Event e,Hit h);
void security_open(void);
void security_draw(void);
void security_input(Event e,Hit h);
void security_tick(void);
bool security_idle(void);
bool profiles_idle(void);
bool backup_idle(void);
void profiles_open(void);
void profiles_draw(void);
void profiles_input(Event e,Hit h);
void profiles_tick(void);
void backup_screen(void);
void backup_draw(void);
void backup_input(Event e,Hit h);
void backup_tick(void);
void maintain_open(void);
void maintain_draw(void);
void maintain_input(Event e,Hit h);
void maintain_tick(void);
void setup_draw(void);
void setup_input(Event e,Hit h);
void setup_tick(void);
void ask_power(void);
void request_power(bool restart);
void apply_preferences(void);
enum InstallPhase { INST_OFF, INST_SCAN, INST_WRITE, INST_CHECK, INST_FS, INST_GPT, INST_DONE, INST_ERROR };
typedef struct {
    enum InstallPhase phase;
    int percent;
    u64 checked,total;
    const char *error;
} InstallStatus;
extern InstallStatus job;
bool install_start(int index,Preferences settings,bool confirmed);
bool install_start_key(int index,Preferences settings,bool confirmed,const VaultKey *key);
bool install_profiles(int index,Preferences settings,bool confirmed,const VaultKey *key,unsigned count);
void install_step(void);
void install_cancel(void);
#endif
