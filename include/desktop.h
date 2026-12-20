#ifndef PRUVA_DESKTOP_H
#define PRUVA_DESKTOP_H
#include "setup.h"
#include "clipboard.h"

enum AppIndex {
    APP_FILES,APP_WEB,APP_NOTES,APP_PHOTOS,APP_PAINT,APP_CALENDAR,APP_CALC,APP_MUSIC,
    APP_CLOCK,APP_TERM,APP_SHEET,APP_GAME,APP_ORBIT,APP_SAND,APP_TRANSFER,APP_MONITOR,APP_PLAYER,APP_STUDIO,APP_ARCHIVE,APP_SETTINGS,APP_GUIDE,APP_VIDEO,APP_PAPER,APP_WRITER,APP_RECORDER,APP_SETUP,APP_COUNT
};
enum { POP_CLOSED,POP_LAUNCH,POP_QUICK,POP_DATE,POP_CONTEXT,POP_POWER,POP_SWITCH,POP_SPACES,POP_DOCK,POP_ALERTS,POP_FILE,POP_CLIPBOARD };
enum { TITLE=48, TOPBAR=38 };
typedef struct {const char *name,*keywords;int icon,w,h,minw,minh;} AppInfo;
typedef struct {
    Rect frame,restore;
    bool open,hidden,maximized,snapped;
    u8 space;
} Window;
extern const AppInfo apps[APP_COUNT];
extern Window windows[APP_COUNT];
extern int popup;
extern char clipboard[32768];
extern bool modal_open;
int foreground(void);
int dock_height(void);
int desk_bottom(void);
Rect content(int app);
void launch(int app,int parameter);
void close_app(int app);
void focus_window(int app);
void hide_window(int app);
void maximize(int app);
void snap(int app,int side);
void toggle_desktop(void);
void draw_windows(void);
bool desktop_exposed(Rect region);
void animation_begin(void);
void animation_end(void);
void animation_backdrop(int app,Rect content);
void animation_request(int app);
bool animation_present(void);
void resize_windows(int old_width,int old_height);
void display_change(int scale);
void window_paper(Rect r,int sidebar);
enum { DESKTOPS=3 };
extern int active_space;
void space_go(int dir,bool move);
int window_by_depth(int j);
void move_to_space(int a,int dir);
void spaces_begin(void);
void spaces_draw(void);
void spaces_input(Event e,Hit h);
void window_preview(int a,Rect r,int radius);
void windows_tick(void);
void switch_windows(int direction);
void switch_pick(int index);
void draw_switcher(int action);
void windows_event(Event e,Hit h);
void windows_move(Event e);
bool windows_release(Event e);
void app_begin(int id,int parameter);
void app_draw(int id,Rect r);
void app_input(int id,Event e,Hit h);
bool app_end(int id);
void apps_tick(void);
void master_volume(int level);
void master_mute(void);
void desktop_begin(void);
void desktop_draw(void);
void desktop_input(Event e,Hit h);
void desktop_tick(void);
void toast(int sym,const char *message);
void set_popup(int p);
void view_file(int id);
int file_icon(int id);
void switch_look(void);
void switch_layout(void);
void set_light(int n);
void draw_month(Rect r,int year,int month,int selection,int action);
void calendar_show(int year,int month,int day);
void settings_show(int page);
void rename_file(int id);
void new_folder(int parent);
void new_note(int parent);
bool flush_editors(void);
typedef bool (*Submit)(int value,const char *line);
void prompt(const char *title,const char *caption,const char *existing,const char *button,int value,Submit cb);
void confirm_action(const char *title,const char *caption,const char *button,int value,Submit cb);
void modal_error(const char *reason);
void draw_prompt(void);
void prompt_input(Event e,Hit h);
bool save_changes(void);
bool edit_line(Event e,char *buffer,int capacity,int *position,bool *select_all);
#endif
