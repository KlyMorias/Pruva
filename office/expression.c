#include "inside.h"
/* File formats can encode links and commands inside formula strings.
 * Only produce references to the current sheet and known local names. */
static bool digit(char c){return c>='0'&&c<='9';}
static bool letter(char c){return (c|32)>='a'&&(c|32)<='z';}
static bool send(char **dst,const char *limit,const char *s,int n){
    if(n<0||limit-*dst<n)return false;
    memcpy(*dst,s,n);*dst+=n;return true;
}
static bool ref(const char **at,char **dst,const char *limit,bool source_odf,bool target_odf){
    const char *p=*at;
    if(source_odf){
        if(*p!='.')return false;
        p++;
    }
    if(target_odf&&!send(dst,limit,".",1))return false;
    const char *begin=p;
    if(*p=='$')p++;
    if(!letter(*p))return false;
    p++;
    if(*p=='$')p++;
    int row=0;
    while(digit(*p)){
        row=row*10+*p++-'0';
        if(row>SHEET_ROWS)return false;
    }
    if(!row||!send(dst,limit,begin,p-begin))return false;
    *at=p;return true;
}
bool office_expression(const char *p,char *dst,bool ods,bool export){
    static const char names[][2][10]={{"SUM","TOPLA"},{"AVERAGE","ORTALAMA"},{"MIN","ENAZ"},{"MAX","ENCOK"},{"COUNT","SAY"}};
    bool from_ods=ods&&!export,to_ods=ods&&export;
    char *end=dst+CELL_LIMIT-1;
    if(from_ods){
        if(!strncmp(p,"of:=",4))p+=4;
        else if(!strncmp(p,"oooc:=",6))p+=6;
        else return false;
    }else if(export){
        if(*p!='=')return false;
        p++;
    }
    if(to_ods&&!send(&dst,end,"of:=",4))return false;
    if(!export&&!send(&dst,end,"=",1))return false;
    int nesting=0;
    bool operand=true,range=false,any=false;
    while(*p){
        if(*p==' '||*p=='\t'){p++;continue;}
        if(*p=='('&&operand){
            if(++nesting>42||!send(&dst,end,p++,1))return false;
            continue;
        }
        if(*p==')'&&!operand){
            if(--nesting<0||!send(&dst,end,p++,1))return false;
            continue;
        }
        if(*p=='+'||*p=='-'||((*p=='/'||*p=='*')&&!operand)){
            if(!send(&dst,end,p++,1))return false;
            operand=true;continue;
        }
        if(!operand)return false;
        if(digit(*p)||*p=='.'){
            const char *b=p;
            while(digit(*p))p++;
            if(*p=='.'){
                p++;if(!digit(*p))return false;
                while(digit(*p))p++;
            }
            if(!send(&dst,end,b,p-b))return false;
        }else if(letter(*p)&&letter(p[1])){
            char name[12]={0};int n=0;
            while(letter(*p)){
                if(n>=COUNT(name)-1)return false;
                name[n++]=*p++&~32;
            }
            int i=0;
            while(i<COUNT(names)&&strcmp(name,names[i][0])&&strcmp(name,names[i][1]))i++;
            if(i==COUNT(names)||*p!='('||!send(&dst,end,names[i][0],strlen(names[i][0])))return false;
            range=true;continue;
        }else{
            if(from_ods&&*p++!='[')return false;
            if(to_ods&&!send(&dst,end,"[",1))return false;
            if(!ref(&p,&dst,end,from_ods,to_ods))return false;
            if(*p==':'){
                if(!range||!send(&dst,end,p++,1)||!ref(&p,&dst,end,from_ods,to_ods))return false;
            }
            if(from_ods&&*p++!=']')return false;
            if(to_ods&&!send(&dst,end,"]",1))return false;
        }
        operand=false;range=false;any=true;
    }
    *dst=0;
    return any&&!operand&&!nesting;
}
