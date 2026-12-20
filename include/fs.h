#ifndef PRUVA_FS_H
#define PRUVA_FS_H
#include "storage.h"
#include "platform.h"
#include "vault.h"
#include "ipv4.h"
enum { FS_ROOT=0, FS_DOCS=1, FS_PICTURES=2, FS_MUSIC=3, FS_DESK=4, FS_TRASH=5, FS_FIRST=8,
       FS_MAX=512, FS_CAP=15*1024*1024, FS_NAME=72, MAX_EVENTS=64, MAX_BOOKMARKS=10 };
enum { NODE_NONE,NODE_FOLDER,NODE_NOTE,NODE_PICTURE,NODE_WALL,NODE_SONG,NODE_AUDIO,NODE_PROGRAM,NODE_BINARY,NODE_TABLE,NODE_ARCHIVE,NODE_VIDEO,NODE_PDF,NODE_WORD,NODE_BOOK,NODE_ICAL,NODE_COUNT };
static inline bool regular_file(int kind){
    return kind>=NODE_NOTE&&kind<NODE_COUNT&&kind!=NODE_WALL;
}
static inline bool stream_file(int kind){
    return kind==NODE_BINARY||kind==NODE_AUDIO||kind==NODE_VIDEO;
}
typedef struct {
    char name[48];
    u8 dark,wall,accent,us;
    i16 timezone;
    u8 speed,light,muted,seconds,show_desktop,compact_dock,reduce_motion,automatic;
    u32 record;
    u16 wall_file;
    u8 player_level,file_grid,icon_style,glass;
    EthernetConfig ethernet;
    u8 master_gain,pin_version,pinned[28],screen_scale,cursor_size,contrast,quiet,app_bytes[4],auto_lock,event_rule[MAX_EVENTS],reserved[2];
} Preferences;
typedef struct {
    char name[FS_NAME];
    u32 pos,len;
    u16 parent,origin;
    u8 type,flags;
    u16 tag;
    Date modified;
} Node;
typedef struct {i16 year;u8 month,day;char text[96];} Reminder;
typedef struct { u64 lba; u32 chunks,reserved; } Span;
typedef struct {
    Span area;
    u8 identity[16],digest[32];
} Extent;
_Static_assert(sizeof(Extent)==64,"PruvaStore descriptor");
typedef struct {
    Preferences settings;
    Node nodes[FS_MAX];
    Reminder reminders[MAX_EVENTS];
    char bookmarks[MAX_BOOKMARKS][160];
    u32 used;
    /* Immutable extents can be shared between copies. These fields belong
     * to the same authenticated root as the tree, not a separate journal. */
    Extent objects[FS_MAX];
    Span previous[FS_MAX];
} State;
extern State state;
#define prefs (state.settings)
static inline int master_level(void){return prefs.master_gain?clamp(prefs.master_gain-1,0,100):100;}
extern Drive *volume;
enum ProfileStatus { PROFILE_MISSING, PROFILE_FREE, PROFILE_OPEN, PROFILE_LOCKED, PROFILE_DAMAGED };
extern unsigned active_profile;
extern bool profile_picker;
unsigned profile_count(void);
enum ProfileStatus profile_status(unsigned index);
bool profile_select(unsigned index);
bool profile_return(void);
bool profile_create(unsigned index,const char *name,const VaultKey *key,bool confirmed);
void profile_identity(u8 out[16],const u8 uuid[16],unsigned index);
extern bool fs_failed,fs_recovered,fs_dirty,fs_locked,fs_encrypted;
extern u8 fs_salt[16];
bool fs_unlock(const VaultKey *key);
bool fs_seed_key(Drive *d,const u8 uuid[16],Preferences setup,const VaultKey *key);
extern u64 fs_generation;
extern int volume_slot;
void fs_init(void);
u8 *fs_reserve_empty(int id,u32 bytes);
u8 *fs_staging(u32 bytes);
bool fs_publish_staged(int id,u32 bytes);
extern u32 file_revision[FS_MAX];
void fs_change(void);
enum { FS_WHOLE=8*1024*1024, FS_FILE_LIMIT=512*1024*1024, FS_CHUNK=65536 };
bool fs_chunked(int id);
bool fs_read_at(int id,u32 offset,void *data,u32 count);
typedef bool (*FsReader)(void *context,u8 *dest,u32 bytes);
bool fs_stream_write(int id,u32 bytes,FsReader read,void *ctx);
bool fs_fingerprint(int id,u8 digest[32]);
u64 fs_store_capacity(void);
u64 fs_store_used(void);
u32 fs_max_stream(void);
u64 fs_used(void);
u64 fs_capacity(void);
void fs_size(char *dest,int cap,u64 bytes);
void fs_auto(void);
bool fs_save(void);
bool fs_seed(Drive *d,const u8 uuid[16],Preferences setup);
bool fs_mount(Drive *d,const u8 uuid[16]);
Node *node(int id);
bool folder(int id);
bool valid_name(const char *s);
bool fs_child(int root,int id);
const u8 *fs_data(int i);
int fs_find(int parent,const char *name);
enum { FS_PATH=FS_NAME*FS_MAX+2 };
int fs_lookup(int parent,const char *name);
int fs_resolve(int base,const char *s);
bool fs_path(int id,char *text,int capacity);
bool fs_move(int id,int parent);
bool fs_spare_name(int parent,const char *original,char output[FS_NAME]);
const char *fs_batch(const int *source,int count,int parent,bool move,int *result);
bool fs_rename(int id,const char *name);
int fs_create(int parent,int type,const char *name);
int fs_unique(int parent,int type,const char *prefix,const char *suffix);
bool fs_write(int id,const void *p,u32 n);
bool fs_trash(int id);
bool fs_remove(int id);
bool fs_restore(int id);
int fs_count(int parent);
int fs_event(int y,int m,int d);
int fs_write_event(int id,int y,int m,int d,const char *s);
void size_str(char *s,int cap,u32 n);
#endif
