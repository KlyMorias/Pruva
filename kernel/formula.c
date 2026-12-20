/* A deliberately small expression language, never a shell or macro
 * interpreter. Formula references are confined to the current worksheet. */
#include "sheet.h"
#include "input.h"

enum { MAX_DEPTH=48, JOB_BUDGET=160000 };
static const double limit=1.0e12;
typedef struct { const char *at;CalcTable *book;int depth; } Parser;
typedef struct {int x,y;bool keep_x,keep_y;} Reference;
static char upper(char c){return c>='a'&&c<='z'?c-32:c;}
static bool letter(char ch){return upper(ch)>='A'&&upper(ch)<='Z';}
static bool digit(char ch){return ch>='0'&&ch<='9';}
static void skip(Parser *p){while(*p->at==' '||*p->at=='\t')p->at++;}
static Value error(ValueKind kind){return (Value){.kind=kind};}
static Value number(double x){
    if(!(x>=-limit&&x<=limit))return error(V_LIMIT);
    return (Value){x,V_NUMBER};
}
static Value numeric(Value v){
    if(v.kind==V_BLANK)return number(0);
    if(v.kind==V_TEXT)return error(V_NOTNUM);
    return v;
}
static Value scan_number(Parser *p){
    const char *s=p->at;
    int n=0;
    double x=0.0;
    while(digit(*s)){x=x*10+*s++-'0';n++;}
    if(*s=='.'||*s==','){
        double unit=1.0;
        s++;
        while(digit(*s)){
            unit*=0.1;
            x+=(*s++-'0')*unit;n++;
        }
    }
    if(!n)return error(V_MALFORMED);
    p->at=s;
    return number(x);
}
static bool ref(const char **at,Reference *v){
    const char *s=*at;
    v->keep_x=*s=='$';if(v->keep_x)s++;
    if(!letter(*s))return false;
    v->x=upper(*s++)-'A';v->keep_y=*s=='$';
    if(v->keep_y)s++;
    if(!digit(*s))return false;
    int y=0;
    while(digit(*s)){
        if(y<10000)y=y*10+*s-'0';
        s++;
    }
    if(letter(*s))return false;
    v->y=y-1;*at=s;return true;
}
void sheet_shift(char out[CELL_LIMIT],const char *expr,int dy,int dx){
    if(*expr!='='||(!dy&&!dx)){strcopy(out,expr,CELL_LIMIT);return;}
    int k=0;
    for(const char *s=expr;*s;){
        Reference r;
        char label[24];
        if((s==expr||!letter(s[-1]))&&ref(&s,&r)){
            if(!r.keep_y)r.y+=dy;
            if(!r.keep_x)r.x+=dx;
            if(!in_sheet(r.y,r.x))COPY(label,"#REF!");
            else FMT(label,"%s%c%s%d",r.keep_x?"$":"",'A'+r.x,r.keep_y?"$":"",r.y+1);
            int size=strlen(label);
            if(k+size>=CELL_LIMIT)goto fail;
            memcpy(out+k,label,size);k+=size;
        }else{
            if(k+1>=CELL_LIMIT)goto fail;
            out[k++]=*s++;
        }
    }
    out[k]=0;return;
fail:
    *out=0;
}
static Value expression(Parser *p);
static Value calculate(CalcTable *c,int row,int col,int depth);
static Value aggregate(Parser *p){
    char name[18];int k=0;
    while(letter(*p->at)){
        if(k>=COUNT(name)-1)return error(V_MALFORMED);
        name[k++]=upper(*p->at++);
    }
    name[k]=0;skip(p);
    enum { SUM,MEAN,MINIMUM,MAXIMUM,COUNT_N } function;
    if(!strcmp(name,"SUM")||!strcmp(name,"TOPLA"))function=SUM;
    else if(!strcmp(name,"AVERAGE")||!strcmp(name,"ORTALAMA"))function=MEAN;
    else if(!strcmp(name,"MIN")||!strcmp(name,"ENAZ"))function=MINIMUM;
    else if(!strcmp(name,"MAX")||!strcmp(name,"ENCOK"))function=MAXIMUM;
    else if(!strcmp(name,"COUNT")||!strcmp(name,"SAY"))function=COUNT_N;
    else return error(V_MALFORMED);
    if(*p->at!='(')return error(V_MALFORMED);
    p->at++;skip(p);
    Reference a,b;
    if(!ref(&p->at,&a))return error(V_MALFORMED);
    skip(p);b=a;
    if(*p->at==':'){
        p->at++;skip(p);
        if(!ref(&p->at,&b))return error(V_MALFORMED);
        skip(p);
    }
    if(!in_sheet(a.y,a.x)||!in_sheet(b.y,b.x))return error(V_RANGE);
    if(*p->at!=')')return error(V_MALFORMED);
    p->at++;
    Range r=cells(a.y,a.x,b.y,b.x);
    int count=0;
    double result=0;
    for(int y=r.row;y<=r.last_row;y++)for(int x=r.col;x<=r.last_col;x++){
        Value value=calculate(p->book,y,x,p->depth+1);
        if(value.kind==V_TEXT||value.kind==V_BLANK)continue;
        if(value.kind!=V_NUMBER)return value;
        double n=value.number;
        if(function==MINIMUM){if(!count||n<result)result=n;}
        else if(function==MAXIMUM){if(!count||n>result)result=n;}
        else result+=n;
        count++;
    }
    if(function==COUNT_N)return number(count);
    if(function==MEAN)return count?number(result/count):error(V_DIVZERO);
    return number(result);
}
static Value primary(Parser *p){
    skip(p);
    bool negate=false;
    while(*p->at=='+'||*p->at=='-'){
        if(*p->at=='-')negate=!negate;
        p->at++;skip(p);
    }
    if(p->depth>=MAX_DEPTH)return error(V_LIMIT);
    Value v;
    if(*p->at=='('){
        p->at++;p->depth++;v=expression(p);p->depth--;
        if(v.kind!=V_NUMBER)return v;
        skip(p);if(*p->at!=')')return error(V_MALFORMED);
        p->at++;
    }else if(letter(*p->at)||*p->at=='$'){
        Reference cell;
        if(ref(&p->at,&cell))v=numeric(calculate(p->book,cell.y,cell.x,p->depth+1));
        else v=aggregate(p);
    }else if(*p->at=='#')return error(V_RANGE);
    else v=scan_number(p);
    if(v.kind!=V_NUMBER)return v;
    if(negate)v.number=-v.number;
    if(*p->at=='%'){p->at++;v.number*=.01;}
    return v;
}
static Value product(Parser *p){
    Value a=primary(p);
    while(a.kind==V_NUMBER){
        skip(p);char op=*p->at;
        if(op!='*'&&op!='/')break;
        p->at++;Value b=primary(p);
        if(b.kind!=V_NUMBER)return b;
        if(op=='/'&&b.number==0)return error(V_DIVZERO);
        a=number(op=='/'?a.number/b.number:a.number*b.number);
    }
    return a;
}
static Value expression(Parser *p){
    Value a=product(p);
    while(a.kind==V_NUMBER){
        skip(p);char op=*p->at;
        if(op!='+'&&op!='-')break;
        p->at++;
        Value b=product(p);
        if(b.kind!=V_NUMBER)return b;
        a=number(op=='+'?a.number+b.number:a.number-b.number);
    }
    return a;
}
static Value calculate(CalcTable *c,int row,int col,int depth){
    if(!in_sheet(row,col))return error(V_RANGE);
    if(c->work<=0)return error(V_LIMIT);
    c->work--;
    if(c->state[row][col]==2)return c->values[row][col];
    if(c->state[row][col]==1)return error(V_CYCLE);
    if(depth>=MAX_DEPTH)return error(V_LIMIT);
    const char *s=sheet_cell(c->data,row,col);
    c->state[row][col]=1;
    Value v=error(V_BLANK);
    Parser p={s,c,depth};
    if(*s=='='){
        p.at++;v=expression(&p);skip(&p);
        if(*p.at&&v.kind==V_NUMBER)v=error(V_MALFORMED);
    }else if(*s){
        skip(&p);
        bool neg=*p.at=='-';
        if(neg||*p.at=='+')p.at++;
        v=scan_number(&p);
        if(neg)v.number=-v.number;
        if(*p.at=='%'){v.number*=.01;p.at++;}
        skip(&p);
        if(*p.at||v.kind!=V_NUMBER)v=error(V_TEXT);
    }
    c->values[row][col]=v;
    c->state[row][col]=v.kind==V_LIMIT?0:2;
    return v;
}
void sheet_calculate(CalcTable *c,const Sheet *s){
    memset(c->state,0,sizeof c->state);c->data=s;c->work=JOB_BUDGET;
}
Value sheet_value(CalcTable *c,int row,int col){
    if(!c||!c->data||!in_sheet(row,col))return error(V_RANGE);
    if(c->state[row][col]==2)return c->values[row][col];
    return calculate(c,row,col,0);
}
void sheet_format(double n,char *out,int size){
    if(n>limit||n< -limit||n!=n){strcopy(out,"#SINIR",size);return;}
    u64 units=(u64)((n<0?-n:n)*1000000+.5);
    char s[48];FMT(s,"%s%lu,%06u",units&&n<0?"-":"",units/1000000,(u32)(units%1000000));
    int at=strlen(s);while(at&&s[at-1]=='0')s[--at]=0;
    if(at&&s[at-1]==',')s[--at]=0;
    strcopy(out,s,size);
}
const char *sheet_display(CalcTable *c,int row,int col,char *text,int bytes){
    Value v=sheet_value(c,row,col);
    switch(v.kind){
        case V_TEXT:{
            const char *p=sheet_cell(c->data,row,col);
            return p+(*p=='\'');
        }
        case V_BLANK:return "";
        case V_NUMBER:sheet_format(v.number,text,bytes);return text;
        case V_CYCLE:return "#DÖNGÜ";
        case V_NOTNUM:return "#DEĞER";
        case V_RANGE:return "#KONUM";
        case V_DIVZERO:return "#SIFIR";
        case V_LIMIT:return "#SINIR";
        default:return "#HATA";
    }
}
