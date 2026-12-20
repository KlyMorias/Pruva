/* Bounded UTF-8 CSV / TSV storage. The immutable input remains valid
 * until the new sheet has been checked in full. Escaped quotes, embedded
 * newlines, BOM and empty/trailing fields survive a save. */
#include "sheet.h"
#include "input.h"

Range sheet_extent(const Sheet *s){return cells(0,0,max(0,s->rows-1),max(0,s->cols-1));}
void sheet_reset(Sheet *s,char separator){
    memset(s,0,sizeof *s);s->delimiter=separator?separator:',';s->used=1;
}
const char *sheet_cell(const Sheet *s,int row,int col){
    return in_sheet(row,col)?s->text+s->index[row][col]:"";
}
static bool valid_text(const char *p){
    while(*p){
        u32 c=utf8_next(&p);
        if(c==0xfffd||(c<32&&c!=9&&c!=10)||c==127)return false;
    }
    return true;
}
bool sheet_put(Sheet *s,int row,int col,const char *text){
    if(!in_sheet(row,col)||!text||s->index[row][col])return false;
    int n=strlen(text);
    if(n>=CELL_LIMIT||!valid_text(text))return false;
    if(n){
        if(n+1>SHEET_TEXT-s->used)return false;
        s->index[row][col]=s->used;
        memcpy(s->text+s->used,text,n+1);s->used+=n+1;
    }
    s->widths[row]=max(s->widths[row],col+1);
    s->rows=max(s->rows,row+1);s->cols=max(s->cols,col+1);
    return true;
}
static char separator(const char *p,int n){
    bool quoted=false;
    int tabs=0,semis=0;
    for(int i=0;i<n;i++){
        if(p[i]=='"'){quoted=!quoted;continue;}
        if(quoted)continue;
        if(p[i]=='\r'||p[i]=='\n')break;
        if(p[i]==';')semis++;
        else if(p[i]=='\t')tabs++;
    }
    return tabs?'\t':semis?';':',';
}
bool sheet_read(Sheet *out,const void *data,int bytes,char delimiter){
    if(!out||!data||bytes<0||bytes>SHEET_MAX)return false;
    const char *s=data;
    if(bytes>=3&&!memcmp(s,"\xef\xbb\xbf",3)){s+=3;bytes-=3;}
    if(!delimiter)delimiter=separator(s,bytes);
    if(delimiter!=','&&delimiter!=';'&&delimiter!='\t')return false;
    sheet_reset(out,delimiter);
    if(!bytes)return true;
    int pos=0,row=0,col=0;
    for(;;){
        if(!in_sheet(row,col))return false;
        char cell[CELL_LIMIT];int n=0;
        bool quoted=pos<bytes&&s[pos]=='"',closed=false;
        if(quoted)pos++;
        while(pos<bytes){
            char ch=s[pos++];
            if(ch=='"'){
                if(!quoted)return false;
                if(pos<bytes&&s[pos]=='"')pos++;
                else{closed=true;break;}
            }else if(!quoted&&(ch==delimiter||ch=='\r'||ch=='\n')){pos--;break;}
            if(ch=='\r'){if(pos<bytes&&s[pos]=='\n')pos++;ch='\n';}
            if(!ch||n>=CELL_LIMIT-1)return false;
            cell[n++]=ch;
        }
        if(quoted&&!closed)return false;
        cell[n]=0;
        if(!sheet_put(out,row,col,cell))return false;
        if(pos>=bytes)return true;
        char term=s[pos++];
        if(term==delimiter){col++;continue;}
        if(term!='\n'&&term!='\r')return false;
        if(term=='\r'&&pos<bytes&&s[pos]=='\n')pos++;
        if(pos==bytes)return true;
        col=0;row++;
    }
}
static bool area_ok(Range area){
    return in_sheet(area.row,area.col)&&in_sheet(area.last_row,area.last_col)&&
        area.row<=area.last_row&&area.col<=area.last_col;
}
int sheet_write(const Sheet *s,Range r,CalcTable *values,char separator_,char *out,int size){
    if(!s||!out||!area_ok(r)||size<1||(values&&values->data!=s))return -1;
    int count=0;
    bool full=separator_==0;
    char delimiter=full?s->delimiter:separator_;
#define PUT(c) do { if(count>=size-1)return -1;out[count++]=(c); } while(0)
    for(int y=r.row;y<=r.last_row;y++){
        int last=full?min(r.last_col,max(r.col,s->widths[y]-1)):r.last_col;
        if(y>r.row)PUT('\n');
        for(int x=r.col;x<=last;x++){
            if(x>r.col)PUT(delimiter);
            char buffer[70];
            const char *p=values?sheet_display(values,y,x,buffer,sizeof buffer):sheet_cell(s,y,x);
            if(!*p)continue;
            bool quote=strchr(p,delimiter)||strchr(p,'"')||strchr(p,'\n')||
                (full&&(strchr(p,';')||strchr(p,'\t')))||*p==' '||p[strlen(p)-1]==' ';
            if(quote)PUT('"');
            while(*p){if(*p=='"')PUT('"');PUT(*p);p++;}
            if(quote)PUT('"');
        }
    }
    if(full&&s->rows)PUT('\n');
    out[count]=0;
#undef PUT
    return count;
}
bool sheet_alter(Sheet *dest,const Sheet *source,Range box,const Sheet *paste,int dy,int dx){
    if(!dest||!source||source==dest||paste==dest||!area_ok(box))return false;
    if(paste&&!in_sheet(box.row+max(0,paste->rows-1),box.col+max(0,paste->cols-1)))return false;
    sheet_reset(dest,source->delimiter);
    int h=paste?max(paste->rows,1):1,w=paste?max(paste->cols,1):1;
    int bottom=paste?max(source->rows,box.last_row+1):source->rows;
    for(int y=0;y<bottom;y++){
        int maxcol=source->widths[y];
        if(y>=box.row&&y<=box.last_row&&paste)maxcol=max(maxcol,box.last_col+1);
        for(int x=0;x<maxcol;x++){
            const char *v=sheet_cell(source,y,x);
            char adjusted[CELL_LIMIT];
            if(in_range(box,y,x)){
                int r=(y-box.row)%h,c=(x-box.col)%w;
                v=paste?sheet_cell(paste,r,c):"";
                if(paste&&*v=='='&&(dy||dx||y-box.row!=r||x-box.col!=c)){
                    sheet_shift(adjusted,v,dy+y-box.row-r,dx+x-box.col-c);
                    if(!*adjusted)return false;
                    v=adjusted;
                }
            }
            if(!sheet_put(dest,y,x,v))return false;
        }
    }
    return true;
}
static int compare(CalcTable *c,int i,int j,int x,bool down){
    Value a=sheet_value(c,i,x),b=sheet_value(c,j,x);
    if(a.kind==V_BLANK||b.kind==V_BLANK)return (a.kind==V_BLANK)-(b.kind==V_BLANK);
    int cmp;
    if(a.kind==V_NUMBER&&b.kind==V_NUMBER)cmp=(a.number>b.number)-(a.number<b.number);
    else if(a.kind==V_NUMBER||b.kind==V_NUMBER)cmp=(a.kind!=V_NUMBER)-(b.kind!=V_NUMBER);
    else{
        const char *s=sheet_cell(c->data,i,x),*t=sheet_cell(c->data,j,x);
        cmp=0;
        while(*s&&*t&&!cmp)cmp=(int)lower_ch(utf8_next(&s))-(int)lower_ch(utf8_next(&t));
        if(!cmp)cmp=!!*s-!!*t;
    }
    return down?-cmp:cmp;
}
bool sheet_sort(Sheet *out,CalcTable *c,Range r,int key,bool descending){
    if(!out||!c||out==c->data||!area_ok(r)||key<r.col||key>r.last_col)return false;
    int rows[SHEET_ROWS];
    const Sheet *s=c->data;
    for(int i=r.row;i<=r.last_row;i++){
        int j=i;
        while(j>r.row&&compare(c,rows[j-1],i,key,descending)>0){
            rows[j]=rows[j-1];j--;
        }
        rows[j]=i;
    }
    sheet_reset(out,s->delimiter);
    for(int y=0;y<s->rows;y++){
        int width=s->widths[y];
        if(y>=r.row&&y<=r.last_row)width=max(width,min((int)s->widths[rows[y]],r.last_col+1));
        for(int x=0;x<width;x++){
            int origin=in_range(r,y,x)?rows[y]:y;
            const char *v=sheet_cell(s,origin,x);
            char adjusted[CELL_LIMIT];
            if(origin!=y&&*v=='='){
                sheet_shift(adjusted,v,y-origin,0);if(!*adjusted)return false;
                v=adjusted;
            }
            if(!sheet_put(out,y,x,v))return false;
        }
    }
    return true;
}
