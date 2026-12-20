#include "apps.h"
typedef struct {
    void (*begin)(int);
    void (*draw)(Rect);
    void (*event)(Event,Hit);
} Ops;
#define OPS(name) {name##_begin,name##_draw,name##_event}
static const Ops handlers[APP_SETUP]={
    [APP_RECORDER]=OPS(recorder),
    [APP_WRITER]=OPS(writer),[APP_PAPER]=OPS(reader),[APP_VIDEO]=OPS(video),[APP_ARCHIVE]=OPS(archive),[APP_FILES]=OPS(files),[APP_SHEET]=OPS(sheet),[APP_WEB]=OPS(web),[APP_NOTES]=OPS(notes),
    [APP_PHOTOS]=OPS(photos),[APP_PAINT]=OPS(paint),[APP_CALENDAR]=OPS(calendar),
    [APP_CALC]=OPS(calc),[APP_MUSIC]=OPS(music),[APP_CLOCK]=OPS(clockapp),
    [APP_TERM]=OPS(term),[APP_GAME]=OPS(game),[APP_ORBIT]=OPS(orbit),[APP_SAND]=OPS(sand),[APP_MONITOR]=OPS(monitor),[APP_PLAYER]=OPS(player),[APP_STUDIO]=OPS(studio),[APP_TRANSFER]=OPS(transfer),[APP_SETTINGS]=OPS(settings),[APP_GUIDE]=OPS(guide)
};
void app_begin(int id,int arg){if(id>=0&&id<APP_SETUP)handlers[id].begin(arg);}
void app_draw(int id,Rect r){if(id>=0&&id<APP_SETUP)handlers[id].draw(r);}
void app_input(int id,Event e,Hit h){if(id>=0&&id<APP_SETUP)handlers[id].event(e,h);}
bool app_end(int id){
    if(id==APP_RECORDER&&!recorder_finish())return false;
    if(id==APP_FILES)files_close();
    if(id==APP_NOTES&&!notes_flush())return false;
    if(id==APP_SHEET&&!sheet_end())return false;
    if(id==APP_MUSIC)music_stop();
    if(id==APP_PLAYER)player_close();
    if(id==APP_VIDEO)video_close();
    if(id==APP_PAPER)reader_close();
    if(id==APP_WRITER&&!writer_end())return false;
    if(id==APP_PHOTOS)photos_close();
    if(id==APP_TRANSFER)transfer_close();
    if(id==APP_WEB)web_close();
    if(id==APP_ORBIT||id==APP_SAND||id==APP_STUDIO)user_close(id);
    if(id==APP_PAINT&&!paint_end())return false;
    return true;
}
bool editors_allow_trash(int id){
    return writer_allow_trash(id)&&notes_allow_trash(id)&&paint_allow_trash(id)&&sheet_allow_trash(id);
}
bool flush_editors(void){
    bool notes_ok=!windows[APP_NOTES].open||notes_flush();
    bool paint_ok=!windows[APP_PAINT].open||paint_close();
    bool sheet_ok=!windows[APP_SHEET].open||sheet_flush();
    bool word_ok=!windows[APP_WRITER].open||writer_flush();
    return notes_ok&&paint_ok&&sheet_ok&&word_ok;
}
void apps_tick(void){
    recorder_tick();
    monitor_tick();
    if(windows[APP_FILES].open)inspect_tick();
    if(windows[APP_SHEET].open)sheet_tick();
    if(windows[APP_TERM].open)term_tick();
    if(windows[APP_NOTES].open)notes_tick();
    if(windows[APP_CLOCK].open)clockapp_tick();
    if(windows[APP_MUSIC].open)music_tick();
    if(windows[APP_PLAYER].open)player_tick();
    if(windows[APP_VIDEO].open)video_tick();
    if(windows[APP_PAPER].open)reader_tick();
    if(windows[APP_WRITER].open)writer_tick();
    if(windows[APP_GAME].open)game_tick();
    if(windows[APP_TRANSFER].open)transfer_tick();
    painting_tick();
    user_tick();
    web_tick();
}
int file_icon(int i){
    Node *n=node(i);
    if(!n)return I_DOC;
    if(i==FS_TRASH)return I_TRASH;
    switch(n->type){
        case NODE_FOLDER:return I_FOLDER;
        case NODE_WALL:return I_PHOTOS;
        case NODE_PICTURE:return I_PHOTOS;
        case NODE_SONG:return I_MUSIC;
        case NODE_AUDIO:return I_PLAYER;
        case NODE_PROGRAM:return I_STUDIO;
        case NODE_BOOK:case NODE_TABLE:return I_TABLE;
        case NODE_PDF:return I_PAPER;
        case NODE_WORD:return I_WRITER;
        case NODE_ICAL:return I_CALENDAR;
        case NODE_VIDEO:return I_VIDEO;
        case NODE_ARCHIVE:return I_ARCHIVE;
        default:return I_DOC;
    }
}
void file_label(int i,char *s,int cap){
    Node *n=node(i);
    if(!n){*s=0;return;}
    if(folder(i))fmt(s,cap,"%d öğe",fs_count(i));
    else if(n->type==NODE_WALL)strcopy(s,"Duvar kâğıdı",cap);
    else size_str(s,cap,n->len);
}
void view_file(int id){
    Node *n=node(id);if(!n)return;
    if(fs_child(FS_TRASH,id)&&id!=FS_TRASH){toast(S_TRASH,"Önce dosyayı geri yükle.");return;}
    switch(n->type){
        case NODE_FOLDER:launch(APP_FILES,id);break;
        case NODE_NOTE:launch(APP_NOTES,id);break;
        case NODE_WALL:case NODE_PICTURE:launch(APP_PHOTOS,id);break;
        case NODE_SONG:launch(APP_MUSIC,id);break;
        case NODE_AUDIO:launch(APP_PLAYER,id);break;
        case NODE_BOOK:case NODE_TABLE:launch(APP_SHEET,id);break;
        case NODE_PDF:launch(APP_PAPER,id);break;
        case NODE_WORD:launch(APP_WRITER,id);break;
        case NODE_ICAL:launch(APP_CALENDAR,id);break;
        case NODE_VIDEO:launch(APP_VIDEO,id);break;
        case NODE_ARCHIVE:launch(APP_ARCHIVE,id);break;
        case NODE_BINARY:launch(APP_FILES,id);break;
        case NODE_PROGRAM:launch(APP_STUDIO,id);break;
    }
}
