/* The workbook owns its text. No fs_data pointer survives a draw loop
 * or an exchange. Editing and multi-cell operations publish in one step. */
#include "apps.h"
#include "picker.h"
#include "publish.h"
#include "sheet.h"
#include "office_job.h"
enum { NEW=1,OPEN,SAVE,UNDO,REDO,SHARE,EDIT,GRID,SUM,SORT_ASC,SORT_DESC,NAME,SCROLL,HEADER,ROW,PDF,CHOOSE,CANCEL,PAGE_UP,PAGE_DOWN };
enum { VERSIONS=7,ROW_H=29,ROW_NO=45,HEAD_H=28 };

static Sheet *versions[VERSIONS],*scratch,*paste;
static CalcTable *engine;
static int index_,last,file=-1;
static char *encoded,*clipcopy;
static u32 revision;
static bool pending,editing,select_all,copy_shift;
static u64 save_at,last_click;
static int col,row,anchor_x,anchor_y,top,left,across=4,down=5,col_width=114;
static int copy_row,copy_col;
static Rect grid;
static char formula[CELL_LIMIT];
static int caret;
static OfficeJob import;
static char imported[FS_NAME];
static void import_draw(Rect r);
static void import_input(Event e,Hit h);
static Sheet *data(void){return versions[index_];}
static Range selection(void){return cells(row,col,anchor_y,anchor_x);}
static Color green(void){return th.dark?0x77d8b8:0x08765d;}
static bool valid(int id){
    return id>=FS_FIRST&&node(id)&&(node(id)->type==NODE_TABLE||node(id)->type==NODE_BOOK)&&!fs_child(FS_TRASH,id);
}
static void changed(void){
    sheet_calculate(engine,data());
    save_at=now+800;pending=dirty=true;editing=false;
}
static void publish(void){
    if(index_==VERSIONS-1){
        Sheet *old=versions[0];
        memmove(versions,versions+1,(VERSIONS-1)*sizeof *versions);
        versions[VERSIONS-1]=old;index_--;
    }
    index_++;last=index_;
    Sheet *other=versions[index_];versions[index_]=scratch;scratch=other;
    changed();
}
static void undo(bool redo){
    if(editing){editing=false;dirty=true;return;}
    if((redo&&index_==last)||(!redo&&!index_))return;
    index_+=redo?1:-1;changed();
}
static void fit(void){
    top=clamp(top,max(0,row-down+1),row);
    left=clamp(left,max(0,col-across+1),col);
}
static void select_cell(int y,int x,bool extend){
    row=clamp(y,0,SHEET_ROWS-1);col=clamp(x,0,SHEET_COLS-1);
    if(!extend){anchor_y=row;anchor_x=col;}
    fit();dirty=true;
}
static void begin_edit(bool clear){
    fit();
    COPY(formula,clear?"":sheet_cell(data(),row,col));
    caret=strlen(formula);select_all=false;editing=dirty=true;
}
static bool alter(Range r,const Sheet *replacement,int dy,int dx){
    if(!sheet_alter(scratch,data(),r,replacement,dy,dx)){
        toast(S_WARNING,"Tablo boyutu sınırı aşıldı. İşlem uygulanmadı.");return false;
    }
    publish();return true;
}
static bool commit_edit(void){
    if(!editing)return true;
    if(!strcmp(formula,sheet_cell(data(),row,col))){editing=false;dirty=true;return true;}
    sheet_reset(paste,',');
    if(!sheet_put(paste,0,0,formula)){toast(S_WARNING,"Hücrede geçersiz karakter.");return false;}
    return alter(cells(row,col,row,col),paste,0,0);
}
static bool save_to(int id){
    if(node(id)->type==NODE_BOOK){
        int format=office_kind(id);
        u8 *bytes=page_acquire(OFFICE_BYTES);
        if(!bytes)return false;
        u32 n=office_workbook(engine,format,bytes,OFFICE_BYTES);
        bool ok=n&&fs_write(id,bytes,n);
        page_release(bytes);
        if(!ok)return false;
        node(id)->tag=OWN_SHEET;
        file=id;revision=file_revision[id];pending=false;dirty=true;
        logf_("Table: workbook id=%d format=%d size=%u\n",id,format,n);
        return true;
    }
    char old=data()->delimiter;
    if(name_suffix(node(id)->name,".tsv"))data()->delimiter='\t';
    else if(old=='\t'&&name_suffix(node(id)->name,".csv"))data()->delimiter=',';
    int n=sheet_write(data(),sheet_extent(data()),NULL,0,encoded,SHEET_MAX+1);
    if(n<0||!fs_write(id,encoded,n)){data()->delimiter=old;return false;}
    file=id;revision=file_revision[id];pending=false;dirty=true;
    logf_("Table: saved id=%d rows=%d cols=%d\n",id,data()->rows,data()->cols);
    return true;
}
bool sheet_flush(void){
    if(!engine||!commit_edit())return !engine;
    if(!pending)return true;
    bool create=!valid(file)||revision!=file_revision[file];
    int target=create?(*imported?fs_unique(FS_DOCS,NODE_BOOK,"Tablo",".xlsx"):
                      fs_unique(FS_DOCS,NODE_TABLE,"Tablo",".csv")):file;
    if(target>=0&&save_to(target))return true;
    if(create&&target>=0){fs_trash(target);fs_remove(target);}
    toast(S_WARNING,"Tablo kaydedilemedi. Dosya sayısını ve boş alanı kontrol edin.");
    save_at=now+12000;return false;
}
bool sheet_allow_trash(int id){
    return !engine||!fs_child(id,file)||sheet_flush();
}
static void save_now(void){
    if(file<0)pending=true;
    if(!sheet_flush())return;
    if(!volume)toast(S_INFO,"Tablo geçici belleğe kaydedildi.");
    else if(fs_save())toast(S_CHECK,"Tablo diske kaydedildi.");
    else toast(S_WARNING,"Disk kaydı başarısız. Tablo bellekte.");
}
static const char *copy_file(int src,int dir,const char *s){
    (void)src;
    int kind=(name_suffix(s,".xlsx")||name_suffix(s,".ods"))?NODE_BOOK:NODE_TABLE;
    if(kind==NODE_TABLE&&!name_suffix(s,".csv")&&!name_suffix(s,".tsv")){
        if(strchr(s,'.')||strlen(s)>FS_NAME-5)return "CSV, TSV, XLSX veya ODS uzantısı kullan.";
    }
    char name[FS_NAME];COPY(name,s);
    if(!strchr(name,'.'))CAT(name,".csv");
    int id=fs_create(dir,kind,name);
    if(id<0)return "Bu ad kullanılıyor veya klasör dolu.";
    if(!save_to(id)){
        fs_trash(id);fs_remove(id);return "Dosya kaydedilemedi.";
    }
    save_now();return NULL;
}
static void save_as(void){
    if(!commit_edit())return;
    char spare[FS_NAME];int parent=valid(file)?node(file)->parent:FS_DOCS;
    if(fs_spare_name(parent,valid(file)?node(file)->name:*imported?"Tablo.xlsx":"Tablo.csv",spare))
        picker_save(file,NODE_TABLE,parent,spare,copy_file);
}
static void opened(int id){
    index_=last=0;
    Sheet *v=versions[0];versions[0]=scratch;scratch=v;
    file=id;revision=id>=0?file_revision[id]:0;
    sheet_calculate(engine,data());pending=editing=false;last_click=0;
    top=left=0;select_cell(0,0,false);
    logf_("Table: opened id=%d rows=%d cols=%d\n",file,data()->rows,data()->cols);
}
static void load(int id){
    if(!sheet_flush())return;
    office_close(&import);
    if(valid(id)&&node(id)->type==NODE_BOOK){
        office_start(&import,id,-1);return;
    }
    if(valid(id)){
        const u8 *p=fs_data(id);
        if(!p||!sheet_read(scratch,p,node(id)->len,name_suffix(node(id)->name,".tsv")?'\t':0)){
            toast(S_WARNING,"Tablo okunamadı. Mevcut çalışma korunuyor.");return;
        }
    }else{sheet_reset(scratch,',');id=-1;}
    *imported=0;opened(id);
}
bool sheet_end(void){
    if(!sheet_flush())return false;
    office_close(&import);
    *imported=0;return true;
}
void sheet_begin(int arg){
    if(!engine){
        engine=alloc(sizeof *engine,64);
        for(int i=0;i<VERSIONS;i++)versions[i]=alloc(sizeof(Sheet),64);
        scratch=alloc(sizeof(Sheet),64);paste=alloc(sizeof(Sheet),64);
        encoded=alloc(SHEET_MAX+1,64);clipcopy=alloc(sizeof clipboard,64);
        sheet_reset(versions[0],',');sheet_calculate(engine,versions[0]);
    }
    load(valid(arg)?arg:valid(file)?file:-1);
}
void sheet_tick(void){
    if(import.phase){
        office_poll(&import);
        if(import.phase==JOB_READY){
            int id=import.source;
            const OfficeResult *o=import.result;
            int flags=o->flags;
            bool own=node(id)->tag==OWN_SHEET&&o->count==1&&!flags;
            *scratch=o->grid;
            COPY(imported,o->names[o->selected]);
            office_close(&import);
            opened(own?id:-1);
            if(!own)toast(flags&~OFFICE_MULTIPLE?S_WARNING:S_INFO,
                flags&~OFFICE_MULTIPLE?office_warning(flags):"Çalışma sayfası açıldı. Asıl dosya korunuyor.");
        }
        return;
    }
    if(file>=0&&(!valid(file)||revision!=file_revision[file])){
        file=-1;
        if(!pending&&!editing)load(-1);
        dirty=true;
    }
    if(!editing&&pending&&now>=save_at&&!picker_active())sheet_flush();
}
void sheet_clip_origin(int row,int col,bool relative){
    copy_row=row;copy_col=col;copy_shift=relative;
    if(clipcopy){
        secure_erase(clipcopy,sizeof clipboard);
        if(relative)memcpy(clipcopy,clipboard,strlen(clipboard)+1);
    }
}
static bool copy_cells(bool values,bool cut){
    Range r=selection();
    int length=sheet_write(data(),r,values?engine:NULL,'\t',encoded,sizeof clipboard);
    if(length<0){toast(S_WARNING,"Bu seçim panoya sığmıyor.");return false;}
    memcpy(clipboard,encoded,length+1);
    clipboard_cells(r.row,r.col,!cut&&!values);
    if(cut)return alter(r,NULL,0,0);
    toast(S_COPY,values?"Değerler kopyalandı.":"Hücreler kopyalandı.");
    return true;
}
static void paste_cells(void){
    if(!sheet_read(paste,clipboard,strlen(clipboard),'\t')){
        toast(S_WARNING,"Pano içeriği tabloya sığmıyor.");return;
    }
    Range r=selection();
    int h=max(1,paste->rows),w=max(1,paste->cols);
    if(h>1||w>1){
        r.last_row=r.row+h-1;r.last_col=r.col+w-1;
        if(!in_sheet(r.last_row,r.last_col)){toast(S_WARNING,"Seçim tablonun dışına taşıyor.");return;}
    }
    bool shift=copy_shift&&!strcmp(clipcopy,clipboard);
    if(!alter(r,paste,shift?r.row-copy_row:0,shift?r.col-copy_col:0))return;
    select_cell(r.row,r.col,false);anchor_x=r.last_col;anchor_y=r.last_row;
    logf_("Table: pasted %dx%d\n",w,h);
}
static void auto_sum(void){
    if(!commit_edit())return;
    Range r=selection();
    int dest_y=r.last_row+1;
    if(r.row==r.last_row&&r.col==r.last_col){
        if(!row){toast(S_INFO,"Toplamak için hücreleri seçin.");return;}
        dest_y=row;r.row=r.last_row=row-1;
        while(r.row&&*sheet_cell(data(),r.row-1,col))r.row--;
    }
    if(!in_sheet(dest_y,r.col)||*sheet_cell(data(),dest_y,r.col)){
        toast(S_INFO,"Toplamın yazılacağı boş bir hücre seçin.");return;
    }
    select_cell(dest_y,r.col,false);begin_edit(true);
    FMT(formula,"=TOPLA(%c%d:%c%d)",'A'+r.col,r.row+1,'A'+r.last_col,r.last_row+1);
    caret=strlen(formula);
    if(commit_edit())logf_("Table: sum row=%d\n",dest_y+1);
}
static void sort_rows(bool descending){
    if(!commit_edit())return;
    Range r=selection();
    if(r.row==r.last_row){toast(S_INFO,"Sıralanacak satır ve sütunları birlikte seçin.");return;}
    if(!sheet_sort(scratch,engine,r,r.col,descending)){
        toast(S_WARNING,"Seçim sıralanamadı.");return;
    }
    publish();logf_("Table: sorted count=%d\n",r.last_row-r.row+1);
}
static void focus_cell(int y,int x,bool extend){
    if(!commit_edit())return;
    select_cell(y,x,extend);
}
static void action(int act){
    switch(act){
        case NEW:load(-1);break;
        case OPEN:if(sheet_flush())picker_open(APP_SHEET,NODE_TABLE,valid(file)?node(file)->parent:FS_DOCS);break;
        case SAVE:save_now();break;
        case PDF:
            if(commit_edit())print_table(valid(file)?node(file)->name:"Adsız tablo",engine);
            break;
        case SHARE:
            if(file<0)pending=true;
            if(sheet_flush()&&valid(file))launch(APP_TRANSFER,file);
            break;
        case UNDO:case REDO:undo(act==REDO);break;
        case EDIT:if(!editing)begin_edit(false);break;
        case SUM:auto_sum();break;
        case SORT_ASC:case SORT_DESC:sort_rows(act==SORT_DESC);break;
        case NAME:if(valid(file))rename_file(file);else save_as();break;
    }
}
static void keyboard(Event e){
    bool ctrl=e.mods&MOD_CTRL,shift=e.mods&MOD_SHIFT;
    int k=e.key;
    if(ctrl){
        switch(k){
            case KEY_N:load(-1);return;
            case KEY_O:action(OPEN);return;
            case KEY_S:if(shift)save_as();else save_now();return;
            case KEY_Z:case KEY_Y:undo(k==KEY_Y||shift);return;
            case KEY_P:action(PDF);return;
            case KEY_E:action(SHARE);return;
            case KEY_UP:case KEY_DOWN:if(shift){sort_rows(k==KEY_DOWN);return;}break;
        }
    }
    if(k==KEY_ESC){
        if(editing)editing=false;
        else select_cell(row,col,false);
        dirty=true;return;
    }
    if(k==KEY_TAB||k==KEY_ENTER){
        int sign=shift?-1:1;
        focus_cell(row+(k==KEY_ENTER?sign:0),col+(k==KEY_TAB?sign:0),false);return;
    }
    if(editing){
        if(edit_line(e,formula,sizeof formula,&caret,&select_all))dirty=true;
        else if(k==KEY_UP||k==KEY_DOWN)focus_cell(row+(k==KEY_UP?-1:1),col,false);
        return;
    }
    if(ctrl){
        if(k==KEY_A){
            Range r=sheet_extent(data());select_cell(0,0,false);anchor_x=r.last_col;anchor_y=r.last_row;return;
        }
        if(k==KEY_C||k==KEY_X){copy_cells(shift,k==KEY_X);return;}
        if(k==KEY_V){paste_cells();return;}
    }
    switch(k){
        case KEY_F2:begin_edit(false);return;
        case KEY_UP:select_cell(ctrl?0:row-1,col,shift);return;
        case KEY_DOWN:select_cell(ctrl?max(row,data()->rows-1):row+1,col,shift);return;
        case KEY_LEFT:select_cell(row,ctrl?0:col-1,shift);return;
        case KEY_RIGHT:select_cell(row,ctrl?max(col,data()->cols-1):col+1,shift);return;
        case KEY_PGUP:case KEY_PGDN:select_cell(row+(k==KEY_PGUP?-down:down),col,shift);return;
        case KEY_HOME:select_cell(ctrl?0:row,0,shift);return;
        case KEY_END:select_cell(ctrl?max(0,data()->rows-1):row,max(0,data()->cols-1),shift);return;
        case KEY_BACKSPACE:case KEY_DELETE:alter(selection(),NULL,0,0);return;
    }
    if((e.mods&MOD_ALT)&&k==KEY_EQUAL){auto_sum();return;}
    if(e.ch>=32&&!(e.mods&(MOD_CTRL|MOD_ALT|MOD_META))){
        begin_edit(true);edit_line(e,formula,sizeof formula,&caret,&select_all);
    }
}
void sheet_event(Event e,Hit h){
    if(import.phase){import_input(e,h);return;}
    if(e.type==EV_KEY){keyboard(e);return;}
    if(e.type==EV_SCROLL){
        if(e.mods&MOD_SHIFT)left+=e.scroll;
        else top+=e.scroll*3;
        dirty=true;return;
    }
    if(e.type==EV_MOVE||(e.type==EV_PRESS&&e.button==1)){
        if(h.action==GRID){
            int y=clamp((e.y-grid.y)/ROW_H+top,0,SHEET_ROWS-1);
            int x=clamp((e.x-grid.x)/col_width+left,0,SHEET_COLS-1);
            if(e.type==EV_PRESS){
                if(!commit_edit())return;
                if(row==y&&col==x&&last_click&&now-last_click<480){
                    last_click=0;begin_edit(false);return;
                }
                last_click=now;
                select_cell(y,x,e.mods&MOD_SHIFT);
            }else if(!editing)select_cell(y,x,true);
        }else if(h.action==SCROLL){
            top=(e.y-h.r.y-h.index/2)*(SHEET_ROWS-down)/max(1,h.r.h-h.index);dirty=true;
        }
    }
    if(e.type!=EV_RELEASE||e.button!=1)return;
    if(h.action==HEADER&&commit_edit()){
        select_cell(0,h.index,false);anchor_y=max(0,data()->rows-1);
    }else if(h.action==ROW&&commit_edit()){
        select_cell(h.index,0,false);anchor_x=max(0,data()->cols-1);
    }else if(h.action!=GRID)action(h.action);
}
static void toolbar(Rect r){
    int x=r.x+14,y=r.y+9,end=right(r)-14;
    tool(box(x,y,33,34),NEW,0,S_PLUS,"Yeni tablo · Ctrl + N",false);
    tool(box(x+35,y,33,34),OPEN,0,S_FOLDER,"Dosya aç · Ctrl + O",false);
    tool(box(x+70,y,33,34),SAVE,0,S_SAVE,"Kaydet · Ctrl + S",false);
    tool(box(x+105,y,33,34),PDF,0,S_PAPER,"PDF olarak kaydet · Ctrl + P",false);
    int tx=x+151;
    const char *name=valid(file)?node(file)->name:*imported?imported:"Adsız tablo";
    trunc_text(tx,y+17,end-tx-285,B15,th.ink,name);
    tip(box(tx,y,end-tx-285,34),NAME,0,"Dosya adı");
    tool(box(end-274,y,32,34),UNDO,0,S_UNDO,"Geri al · Ctrl + Z",false);
    tool(box(end-241,y,32,34),REDO,0,S_REFRESH,"Yinele · Ctrl + Y",false);
    fill(box(end-202,y+8,1,18),th.line,242);
    tool(box(end-197,y,32,34),SORT_ASC,0,S_UP,"İlk sütuna göre artan sırala",false);
    tool(box(end-165,y,32,34),SORT_DESC,0,S_DOWN,"İlk sütuna göre azalan sırala",false);
    btn(box(end-123,y,80,34),SUM,0,"Topla",0,false,false);
    tool(box(end-33,y,33,34),SHARE,0,S_ARROWS,"Dışa aktar · Ctrl + E",false);
    y+=44;
    Rect namebox=box(x,y,71,34);card(namebox,6);
    char pos[16];FMT(pos,"%c%d",'A'+col,row+1);
    center(cx(namebox),cy(namebox),B14,green(),pos);
    center(x+95,y+17,CODE15,th.subtle,"fx");
    Rect bar=box(x+116,y,end-x-116,34);
    card(bar,6);if(editing)border(bar,6,green(),255);
    Rect prev=clip;clip=intersect(clip,inset(bar,5));
    int w=editing?twn(M14,formula,caret):0;
    int at=bar.x+10-max(0,w-bar.w+23);
    const char *s=editing?formula:sheet_cell(data(),row,col);
    if(editing&&select_all)rounded(box(at-1,y+6,tw(M14,s)+2,22),3,th.accent,65);
    if(!editing&&!*s)text(at,y+17,M13,th.faint,"Değer veya formül girin");
    else text(at,y+17,M14,th.ink,s);
    if(editing&&!select_all)fill(box(at+w,y+8,2,18),green(),255);
    clip=prev;hit(bar,EDIT,0);
}
static void draw_cell(Rect rect,int y,int x,Range selected){
    bool focused=y==row&&x==col;
    bool chosen=in_range(selected,y,x);
    if(chosen&&!focused)fill(rect,green(),32);
    const char *raw=sheet_cell(data(),y,x);
    bool entry=focused&&editing;
    if(!*raw&&!entry)return;
    char formatted[60];
    ValueKind kind=sheet_value(engine,y,x).kind;
    const char *s=entry?formula:sheet_display(engine,y,x,formatted,sizeof formatted);
    bool numeric=!entry&&kind==V_NUMBER;
    Color ink=kind>V_NUMBER&&!entry?th.bad:!entry&&*raw=='='?green():th.ink;
    int space=rect.w-15;
    int width=tw(M14,s);
    if(numeric&&width>space)endtext(right(rect)-7,cy(rect),M14,th.faint,"######");
    else if(numeric)endtext(right(rect)-7,cy(rect),M14,ink,s);
    else trunc_text(rect.x+8,cy(rect),space,M14,ink,s);
}
static void status_bar(Rect r,Range selected){
    int x=r.x+17,y=bottom(r)-22;
    char msg[140];
    if(editing)COPY(msg,"Düzenleniyor    ·    Enter  Onayla    ·    Esc  İptal");
    else if(selected.row==selected.last_row&&selected.col==selected.last_col){
        FMT(msg,"%d satır    ·    %d sütun    ·    %s",data()->rows,data()->cols,data()->delimiter=='\t'?"TSV":"CSV");
    }else{
        int count=0,total=0;double sum=0;
        for(int y=selected.row;y<=selected.last_row;y++)
            for(int i=selected.col;i<=selected.last_col;i++){
                Value v=sheet_value(engine,y,i);total++;
                if(v.kind==V_NUMBER){count++;sum+=v.number;}
            }
        char value[44],mean[44];
        sheet_format(sum,value,sizeof value);
        sheet_format(count?sum/count:0,mean,sizeof mean);
        FMT(msg,"%d hücre    ·    Toplam %s    ·    Ortalama %s",total,value,mean);
    }
    trunc_text(x,y,r.w-194,M13,th.subtle,msg);
    const char *state_=pending||editing?"Düzenleniyor":file<0?"Yeni çalışma":!volume?"Bellekte":
        fs_failed?"Kayıt hatası":fs_dirty?"Kaydediliyor":"Diske kaydedildi";
    endtext(right(r)-18,y,M13,fs_failed?th.bad:th.subtle,state_);
}
void sheet_draw(Rect r){
    toolbar(r);
    int w=r.w-ROW_NO-42;
    across=clamp(w/114,4,SHEET_COLS);down=clamp((r.h-170)/ROW_H,1,SHEET_ROWS);
    col_width=w/across;
    left=clamp(left,0,SHEET_COLS-across);top=clamp(top,0,SHEET_ROWS-down);
    grid=box(r.x+14+ROW_NO,r.y+100+HEAD_H,across*col_width,down*ROW_H);
    Rect head=box(r.x+14,grid.y-HEAD_H,grid.w+ROW_NO,HEAD_H);
    Rect body=box(head.x,head.y,head.w,head.h+grid.h);
    Range selected=selection();
    fill(body,th.card,255);
    fill(head,th.sidebar,255);
    fill(box(head.x,grid.y,ROW_NO,grid.h),th.sidebar,255);
    for(int i=0;i<across;i++){
        int j=i+left;
        Rect q=box(grid.x+i*col_width,head.y,col_width,HEAD_H);
        bool active=j>=selected.col&&j<=selected.last_col;
        if(active||is_hot(HEADER,j))fill(q,green(),active?36:21);
        char letter[2]={'A'+j,0};
        center(cx(q),cy(q),B13,active?green():th.subtle,letter);
        hit(q,HEADER,j);
    }
    hit(grid,GRID,0);
    for(int i=0;i<down;i++){
        int y=grid.y+i*ROW_H,j=top+i;
        Rect q=box(head.x,y,ROW_NO,ROW_H);
        bool active=j>=selected.row&&j<=selected.last_row;
        if(active||is_hot(ROW,j))fill(q,green(),active?36:21);
        char num[10];FMT(num,"%d",j+1);
        center(cx(q),cy(q),M13,active?green():th.subtle,num);
        hit(q,ROW,j);
        for(int col_=0;col_<across;col_++){
            Rect rect=box(grid.x+col_width*col_,y,col_width,ROW_H);
            draw_cell(rect,j,left+col_,selected);
        }
        fill(box(body.x,y,body.w,1),th.line,205);
    }
    for(int i=0;i<across;i++)fill(box(grid.x+i*col_width,head.y,1,body.h),th.line,205);
    border(body,0,th.line,255);
    Rect mark=box(grid.x+(selected.col-left)*col_width,grid.y+(selected.row-top)*ROW_H,
                 (1+selected.last_col-selected.col)*col_width+1,(1+selected.last_row-selected.row)*ROW_H+1);
    Rect old=clip;clip=intersect(clip,inset(grid,-3));
    border(mark,0,green(),255);border(inset(mark,1),0,green(),255);
    fill(box(right(mark)-4,bottom(mark)-4,6,6),green(),255);
    clip=old;
    Rect track=box(right(grid)+4,grid.y,11,grid.h);
    int size=max(20,track.h*down/SHEET_ROWS);
    rounded(box(track.x+3,track.y+(track.h-size)*top/max(1,SHEET_ROWS-down),5,size),2,th.faint,131);
    hit(track,SCROLL,size);
    status_bar(r,selected);
    if(import.phase)import_draw(r);
}

/* Keep the current sheet untouched while the worker reads the package.
 * Selecting a different worksheet creates a fresh isolated read. */
static void select_page(int index){
    if(import.phase!=JOB_CHOOSE||index<0||index>=import.result->count)return;
    if(index==import.result->selected)import.phase=JOB_READY;
    else office_start(&import,import.source,index);
    dirty=true;
}
static void import_input(Event e,Hit h){
    int act=e.type==EV_RELEASE&&e.button==1?h.action:0;
    if(e.type==EV_KEY&&e.key==KEY_ESC)act=CANCEL;
    if(import.phase==JOB_FAILED&&e.type==EV_KEY&&e.key==KEY_ENTER)act=CANCEL;
    if(act==CANCEL){office_close(&import);return;}
    if(import.phase!=JOB_CHOOSE)return;
    int delta=0;
    if(e.type==EV_KEY){
        if(e.key==KEY_ENTER){select_page(import.focus);return;}
        if(e.key==KEY_UP)delta=-1;
        if(e.key==KEY_DOWN)delta=1;
        if(e.key==KEY_PGUP)act=PAGE_UP;
        if(e.key==KEY_PGDN)act=PAGE_DOWN;
    }
    if(e.type==EV_SCROLL)delta=e.scroll>0?1:-1;
    if(act==PAGE_UP)delta=-import.visible;
    if(act==PAGE_DOWN)delta=import.visible;
    if(act==CHOOSE){select_page(h.index);return;}
    import.focus=clamp(import.focus+delta,0,import.result->count-1);dirty=true;
}
static void import_draw(Rect r){
    fill(r,0x0a182a,90);hit(r,ACTION_BODY,0);
    int n=import.phase==JOB_CHOOSE?import.result->count:0;
    int rows=n?clamp((r.h-206)/43,1,min(n,6)):0;
    import.visible=rows;
    int height=n?174+43*rows:204;
    Rect modal=box(cx(r)-228,cy(r)-height/2,456,height);
    panel(modal,24,true);
    int x=modal.x+22,y=modal.y+32;
    bool error=import.phase==JOB_FAILED;
    app_icon(I_TABLE,x,y-14,32);
    text(x+44,y+1,B18,th.ink,n?"Çalışma sayfası seç":error?"Tablo açılamadı":"Tablo açılıyor");
    if(n){
        text(x,y+40,M14,th.subtle,"Seçtiğin sayfayı ayrı bir dosyada düzenleyebilirsin.");
        y+=64;
        import.top=clamp(import.top,max(0,import.focus-rows+1),min(import.focus,n-rows));
        for(int i=0;i<rows;i++){
            int index=import.top+i;
            Rect item=box(x,y+i*43,412,39);
            bool active=import.focus==index;
            rounded(item,12,active?th.selected:is_hot(CHOOSE,index)?th.hover:th.card,245);
            if(active)border(item,12,green(),192);
            symbol(S_TABLE,x+12,cy(item)-9,18,green());
            trunc_text(x+42,cy(item),331,B14,th.ink,import.result->names[index]);
            symbol(S_RIGHT,right(item)-30,cy(item)-8,16,th.subtle);
            hit(item,CHOOSE,index);
        }
        char pos[44];FMT(pos,"%d / %d",import.focus+1,n);
        int by=bottom(modal)-40;
        text(x+6,by,M13,th.subtle,pos);
        if(rows<n){
            tool(box(x+70,by-16,32,32),PAGE_UP,0,S_UP,"Önceki sayfalar",false);
            tool(box(x+104,by-16,32,32),PAGE_DOWN,0,S_DOWN,"Sonraki sayfalar",false);
        }
        btn(box(x+300,by-17,112,35),CHOOSE,import.focus,"Aç",0,true,false);
    }else{
        paragraph(x,y+48,410,M15,th.ink,23,error?office_error(import.error):"Çalışma sayfaları ve hücreler okunuyor.");
    }
    btn(box(n?x+184:x+300,bottom(modal)-57,108,35),CANCEL,0,error?"Kapat":"Vazgeç",0,false,false);
}
