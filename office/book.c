/* Spreadsheet import only follows part names within the same package.
 * Hyperlinks, scripts, external relationships and workbook data sources
 * are never resolved. One visible sheet is imported at a time. */
#include "inside.h"
enum { SHARED=65536,FORMATS=8192,VALUE_DATE=1,VALUE_TIME=2 };
typedef struct {
    char rel[OFFICE_SHEETS][96];
    char *shared[SHARED];
    int count;
    u8 format[FORMATS],cell_format[FORMATS];
    int style_count;
    bool epoch1904;
} Workbook;
typedef struct {
    int row,col,style;
    bool expr,text,overflow;
    char value[CELL_LIMIT],formula[CELL_LIMIT],type[24];
} Cell;
static int workbook(Reader *r,Workbook *b,char *path){
    OfficeResult *out=r->output;Xml *x=&r->xml;
    if(open_part(r,"xl/workbook.xml",false))return OFFICE_INVALID;
    while(xml_next(x)>0){
        if(x->kind!=X_BEGIN)continue;
        if(xml_named(x,"workbookPr"))b->epoch1904=xml_is(x,"date1904","1")||xml_is(x,"date1904","true");
        if(!xml_named(x,"sheet")||!xml_under(x,"sheets"))continue;
        if(xml_is(x,"state","hidden")||xml_is(x,"state","veryHidden")){out->flags|=OFFICE_MULTIPLE;continue;}
        if(out->count==OFFICE_SHEETS){out->flags|=OFFICE_OUTSIDE;continue;}
        int k=out->count++;
        if(xml_attr(x,"id",b->rel[k],sizeof b->rel[k])<=0)return OFFICE_INVALID;
        if(xml_attr(x,"name",out->names[k],OFFICE_NAME)<=0)FMT(out->names[k],"Sayfa %d",k+1);
    }
    if(x->kind==X_BAD||out->selected>=out->count)return OFFICE_INVALID;
    if(out->count>1)out->flags|=OFFICE_MULTIPLE;
    if(open_part(r,"xl/_rels/workbook.xml.rels",false))return OFFICE_INVALID;
    bool found=false;
    while(xml_next(x)>0){
        if(x->kind!=X_BEGIN||!xml_named(x,"Relationship")||!xml_is(x,"Id",b->rel[out->selected]))continue;
        char raw[ZIP_PATH];
        if(found||xml_is(x,"TargetMode","External")||xml_attr(x,"Target",raw,sizeof raw)<=0)return OFFICE_INVALID;
        const char *p=raw;
        if(!strncmp(p,"/xl/",4))p+=4;
        if(strncmp(p,"worksheets/",11)||strstr(p,"..")||strchr(p+11,'/')||!name_suffix(p,".xml")||
                strlen(p)+3>=ZIP_PATH)return OFFICE_UNSUPPORTED;
        fmt(path,ZIP_PATH,"xl/%s",p);
        found=true;
    }
    return found&&x->kind==X_EOF?OFFICE_OK:OFFICE_INVALID;
}
static bool gather(Xml *x,char *s,int cap){
    int n=strlen(s);
    if(n>=cap)return false;
    if(xml_text(x,s+n,cap-n)<0){s[n]=0;return false;}
    return true;
}
static int strings(Reader *r,Workbook *b){
    int status=open_part(r,"xl/sharedStrings.xml",true);
    if(status==OFFICE_UNSUPPORTED)return OFFICE_OK;
    if(status)return status;
    Xml *x=&r->xml;
    char value[CELL_LIMIT]={0};
    bool reading=false,too_big=false;
    while(xml_next(x)>0){
        if(xml_named(x,"si")){
            if(x->kind==X_BEGIN){
                if(reading||b->count>=SHARED)return OFFICE_LIMIT;
                reading=true;too_big=false;*value=0;
            }else{
                if(!reading)return OFFICE_INVALID;
                reading=false;
                if(!too_big){
                    int n=strlen(value)+1;
                    char *str=allocate_part(r,n);
                    if(!str)return OFFICE_NO_MEMORY;
                    memcpy(str,value,n);b->shared[b->count]=str;
                }
                b->count++;
            }
        }else if(x->kind==X_TEXT&&reading&&xml_under(x,"t")&&!xml_under(x,"rPh")){
            if(!gather(x,value,sizeof value))too_big=true;
        }
    }
    return x->kind==X_BAD?OFFICE_INVALID:OFFICE_OK;
}
static int date_style(const char *p){
    int result=0;
    bool quoted=false,bracket=false;
    for(;*p;p++){
        if(*p=='"'&&!bracket){quoted=!quoted;continue;}
        if(quoted)continue;
        if(*p=='['){bracket=true;continue;}
        if(*p==']'){bracket=false;continue;}
        if(bracket)continue;
        if(*p=='\\'||*p=='_'||*p=='*'){if(p[1])p++;continue;}
        if(*p==';')break;
        if((*p|32)=='y'||(*p|32)=='d')result|=VALUE_DATE;
        if((*p|32)=='h'||(*p|32)=='s')result|=VALUE_TIME;
    }
    return result;
}
static int formats(Reader *r,Workbook *b){
    for(int i=14;i<=17;i++)b->format[i]=VALUE_DATE;
    for(int i=18;i<=21;i++)b->format[i]=VALUE_TIME;
    b->format[22]=VALUE_DATE|VALUE_TIME;
    b->format[45]=b->format[47]=VALUE_TIME;
    int status=open_part(r,"xl/styles.xml",true);
    if(status==OFFICE_UNSUPPORTED)return OFFICE_OK;
    if(status)return status;
    Xml *x=&r->xml;
    while(xml_next(x)>0){
        if(x->kind!=X_BEGIN)continue;
        if(xml_named(x,"numFmt")){
            char raw[192];
            int i=xml_int(x,"numFmtId",-1);
            if(i>=0&&i<FORMATS&&xml_attr(x,"formatCode",raw,sizeof raw)>0)b->format[i]=date_style(raw);
        }else if(xml_named(x,"xf")&&xml_under(x,"cellXfs")&&b->style_count<FORMATS){
            int i=xml_int(x,"numFmtId",0);
            b->cell_format[b->style_count++]=i>=0&&i<FORMATS?b->format[i]:0;
        }
    }
    return x->kind==X_BAD?OFFICE_INVALID:OFFICE_OK;
}
static int days(int year,int month){
    const u8 lens[]={31,28,31,30,31,30,31,31,30,31,30,31};
    return lens[month-1]+(month==2&&year%4==0&&(year%100!=0||year%400==0));
}
static bool date_serial(const char *s,bool later,int kind,char *v){
    if(!*s)return false;
    int day=0,n=0,denom=1;
    while(*s>='0'&&*s<='9'){
        day=day*10+*s++-'0';if(day>=3000000)return false;
    }
    if(*s=='.'){
        s++;
        while(*s>='0'&&*s<='9'){
            if(denom<100000000){n=n*10+*s-'0';denom*=10;}
            s++;
        }
    }
    if(*s)return false;
    int sec=((u64)n*86400+denom/2)/denom;
    if(sec==86400){day++;sec=0;}
    int y=later?1904:1900,m=1;
    bool fake=!later&&day==60;
    if(!later)day-=day>60?2:1;
    if(day<0&&(kind&VALUE_DATE))return false;
    if(kind&VALUE_DATE){
        if(fake){m=2;day=28;}
        else{
            while(day>=365+(days(y,2)==29)){day-=365+(days(y,2)==29);y++;}
            while(day>=days(y,m)){day-=days(y,m);m++;}
        }
        fmt(v,CELL_LIMIT,"%04d-%02d-%02d",y,m,day+1);
    }else *v=0;
    if(kind&VALUE_TIME){
        int len=strlen(v);fmt(v+len,CELL_LIMIT-len,"%s%02d:%02d:%02d",len?" ":"",sec/3600,sec/60%60,sec%60);
    }
    return true;
}
static bool address(const char *s,int *y,int *x){
    int col=0;
    while(*s>='A'&&*s<='Z'){
        col=col*26+1+*s++-'A';if(col>16384)return false;
    }
    int row=xml_number(s,0);
    if(!col||row<1||row>1048576)return false;
    *x=col-1;*y=row-1;return true;
}
static int put(Reader *r,Workbook *b,Cell *c,bool ods){
    OfficeResult *out=r->output;
    if(!in_sheet(c->row,c->col)){
        if(*c->value||c->expr||c->overflow)out->flags|=OFFICE_OUTSIDE;
        return OFFICE_OK;
    }
    if(c->overflow)return OFFICE_LIMIT;
    char data[CELL_LIMIT]={0};
    const char *value=c->value;
    if(!strcmp(c->type,"s")){
        int id=xml_number(value,-1);
        if(id<0||id>=b->count)return OFFICE_INVALID;
        if(!b->shared[id])return OFFICE_LIMIT;
        value=b->shared[id];c->text=true;
    }else if(!strcmp(c->type,"b"))value=xml_number(value,0)?"TRUE":"FALSE";
    else if(!strcmp(c->type,"str")||!strcmp(c->type,"inlineStr"))c->text=true;
    else if(!ods&&c->style>=0&&c->style<b->style_count&&b->cell_format[c->style]&&
            date_serial(value,b->epoch1904,b->cell_format[c->style],data))value=data;
    if(c->expr){
        char expression[CELL_LIMIT];
        if(office_expression(c->formula,expression,ods,false)){
            if(!sheet_put(&out->grid,c->row,c->col,expression))return OFFICE_LIMIT;
            return OFFICE_OK;
        }
        out->flags|=OFFICE_FORMULAS;
        if(!*value)value=*c->formula?c->formula:"#FORMÜL";
        c->text=true;
    }
    if(!*value)return OFFICE_OK;
    if(*value=='='||(c->text&&(*value=='+'||*value=='@'||*value=='-'))){
        char quoted[CELL_LIMIT];
        if(strlen(value)>=CELL_LIMIT-1)return OFFICE_LIMIT;
        FMT(quoted,"'%s",value);
        return sheet_put(&out->grid,c->row,c->col,quoted)?OFFICE_OK:OFFICE_LIMIT;
    }
    return sheet_put(&out->grid,c->row,c->col,value)?OFFICE_OK:OFFICE_LIMIT;
}
static int read_excel(Reader *r,Workbook *b,const char *path){
    int status=open_part(r,path,false);if(status)return status;
    Xml *x=&r->xml;
    Cell c={0};
    bool seen=false;
    int row=-1,col=-1,cell=0,table=0;
    while(xml_next(x)>0){
        if(x->kind==X_TEXT){
            if(!cell)continue;
            if(xml_under(x,"v")||(xml_under(x,"is")&&xml_under(x,"t")&&!xml_under(x,"rPh"))){
                if(!gather(x,c.value,sizeof c.value))c.overflow=true;
            }else if(xml_under(x,"f")&&!gather(x,c.formula,sizeof c.formula))c.overflow=true;
            continue;
        }
        if(x->kind==X_END){
            if(cell>x->depth){
                status=put(r,b,&c,false);if(status)return status;
                cell=0;
            }
            if(table>x->depth)table=0;
            continue;
        }
        if(x->depth==1&&!xml_named(x,"worksheet"))return OFFICE_INVALID;
        if(xml_named(x,"sheetData")){table=x->depth;seen=true;continue;}
        if(xml_named(x,"drawing"))r->output->flags|=OFFICE_PICTURES;
        if(xml_named(x,"mergeCells")||xml_named(x,"conditionalFormatting"))r->output->flags|=OFFICE_STYLES;
        if(!table)continue;
        if(xml_named(x,"row")){
            if(cell)return OFFICE_INVALID;
            row=xml_int(x,"r",row+2)-1;col=-1;
            if(row<0||row>=1048576)return OFFICE_INVALID;
        }else if(xml_named(x,"c")){
            if(cell||row<0)return OFFICE_INVALID;
            c=(Cell){.row=row,.col=col+1,.style=xml_int(x,"s",0)};
            char address_text[24];int n=xml_attr(x,"r",address_text,sizeof address_text);
            if(n<0||(n>0&&!address(address_text,&c.row,&c.col))||c.row!=row)return OFFICE_INVALID;
            if(xml_attr(x,"t",c.type,sizeof c.type)<0)return OFFICE_INVALID;
            cell=x->depth;col=c.col;
        }else if(cell&&xml_named(x,"f"))c.expr=true;
    }
    return x->kind==X_EOF&&seen?OFFICE_OK:OFFICE_INVALID;
}
static int repeat(Reader *r,Workbook *book,const Cell *cell,int rows,int cols){
    if(!*cell->value&&!cell->expr&&!cell->overflow)return OFFICE_OK;
    if(cell->row+rows>SHEET_ROWS||cell->col+cols>SHEET_COLS)r->output->flags|=OFFICE_OUTSIDE;
    for(int y=cell->row;y<min(SHEET_ROWS,cell->row+rows);y++){
        for(int x=cell->col;x<min(SHEET_COLS,cell->col+cols);x++){
            Cell c=*cell;c.row=y;c.col=x;
            int status=put(r,book,&c,true);if(status)return status;
        }
    }
    return OFFICE_OK;
}
static int read_ods(Reader *r,Workbook *b){
    int status=open_part(r,"content.xml",false);if(status)return status;
    OfficeResult *out=r->output;Xml *x=&r->xml;
    int row=0,col=0,rows=0,cols=0,cell=0,table=0,line=0,skip=0;
    bool plain=false;
    Cell c={0};
    while(xml_next(x)>0){
        if(skip){if(x->depth<skip)skip=0;continue;}
        if(x->kind==X_TEXT){
            if(cell&&plain&&xml_under(x,"p")&&!gather(x,c.value,sizeof c.value))c.overflow=true;
            continue;
        }
        if(x->kind==X_END){
            if(cell>x->depth){
                status=repeat(r,b,&c,rows,cols);if(status)return status;
                cell=0;col=min(16384,col+cols);
            }
            if(line>x->depth){line=0;row=min(1048576,row+rows);}
            if(table>x->depth)table=0;
            continue;
        }
        if(xml_named(x,"table")&&xml_under(x,"spreadsheet")){
            if(table){out->flags|=OFFICE_TABLES;skip=x->depth;continue;}
            if(xml_is(x,"display","false")){out->flags|=OFFICE_MULTIPLE;skip=x->depth;continue;}
            if(out->count==OFFICE_SHEETS){out->flags|=OFFICE_OUTSIDE;skip=x->depth;continue;}
            int index=out->count++;
            if(xml_attr(x,"name",out->names[index],OFFICE_NAME)<=0)FMT(out->names[index],"Sayfa %d",index+1);
            if(index!=out->selected)skip=x->depth;
            else table=x->depth;
            continue;
        }
        if(!table)continue;
        if(xml_named(x,"table-row")){
            if(line)return OFFICE_INVALID;
            rows=xml_int(x,"number-rows-repeated",1);col=0;line=x->depth;
            if(rows<1||rows>1048576)return OFFICE_LIMIT;
        }else if(xml_named(x,"table-cell")||xml_named(x,"covered-table-cell")){
            if(!line||cell)return OFFICE_INVALID;
            cols=xml_int(x,"number-columns-repeated",1);
            if(cols<1||cols>16384)return OFFICE_LIMIT;
            cell=x->depth;c=(Cell){.row=row,.col=col};
            if(xml_attr(x,"formula",c.formula,sizeof c.formula)<0)c.overflow=true;
            c.expr=*c.formula!=0;
            const char *key=xml_is(x,"value-type","date")?"date-value":
                    xml_is(x,"value-type","boolean")?"boolean-value":
                    xml_is(x,"value-type","time")?"time-value":
                    xml_is(x,"value-type","string")?"string-value":"value";
            int n=xml_attr(x,key,c.value,sizeof c.value);
            if(n<0)c.overflow=true;
            plain=!n;c.text=plain||xml_is(x,"value-type","string");
        }else if(cell){
            if(xml_named(x,"annotation")||xml_named(x,"frame")){
                out->flags|=OFFICE_OBJECTS;skip=x->depth;
            }else if(plain){
                int n=strlen(c.value);
                if(xml_named(x,"s")){
                    int count=xml_int(x,"c",1);
                    if(count<=0||count>=CELL_LIMIT-n)c.overflow=true;
                    else{memset(c.value+n,' ',count);c.value[n+count]=0;}
                }else if((xml_named(x,"p")&&n)||xml_named(x,"line-break")||xml_named(x,"tab")){
                    if(n+1>=CELL_LIMIT)c.overflow=true;
                    else{c.value[n]=xml_named(x,"tab")?'\t':'\n';c.value[n+1]=0;}
                }
            }
        }
    }
    if(out->count>1)out->flags|=OFFICE_MULTIPLE;
    return x->kind==X_EOF&&out->count>out->selected?OFFICE_OK:OFFICE_INVALID;
}
int office_book(Reader *r,bool ods,int index){
    Workbook *b=allocate_part(r,sizeof *b);
    if(!b)return OFFICE_NO_MEMORY;
    r->output->selected=index;
    sheet_reset(&r->output->grid,',');
    if(ods)return read_ods(r,b);
    char path[ZIP_PATH];
    int status=workbook(r,b,path);
    if(!status)status=strings(r,b);
    if(!status)status=formats(r,b);
    return status?status:read_excel(r,b,path);
}
