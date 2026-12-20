#include "sheet.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static Sheet input,temp,dest;
static CalcTable cache;
static char bytes[SHEET_MAX+1],expr[CELL_LIMIT];
static const char *sample="\xef\xbb\xbfÜrün;Adet;Fiyat;Tutar\r\n"
    "\"Rulo, beyaz\";2;4,5;=B2*C2\r\n"
    "\"Kalem \"\"HB\"\"\";4;0,5;=B3*C3\r\n"
    "\"Uzun\r\nsatır\";1;0,25;=B4*C4\r\n"
    "Toplam;;;=TOPLA(D2:D4)\r\n";
static void equals(int row,int col,const char *value){
    char buf[70];const char *v=sheet_display(&cache,row,col,buf,sizeof buf);
    if(strcmp(v,value))fprintf(stderr,"Mismatch %d %d: %s != %s\n",row,col,v,value);
    assert(!strcmp(v,value));
}
static void formulas(void){
    const char *tests[][2]={
        {"12,80","12,8"},{"0.125","0,125"},{"=(A1+3,2)/2","8"},{"=A2*20%","0,025"},
        {"=Average(A1:A2)","6,4625"},{"=MIN(A1:A6)","#DÖNGÜ"},{"=0/0","#SIFIR"},
        {"=5 +", "#HATA"},{"=Z257","#KONUM"},{"=A11","#DÖNGÜ"},{"=A10","#DÖNGÜ"},
        {"=COUNT(A1:A5)","5"},{"=MAX(A1:A2)","12,8"},{"=3*2+5%","6,05"},
        {"=1+2*-(3+2)","-9"},{"'7","7"},{"=A16+2","#DEĞER"},
        {"=SUM($B1:C$2)","0"},{"=Z256+37","37"},{"=AVG(X3)","#HATA"},
        {"=A1*1000000000000","#SINIR"},{"=1/3","0,333333"},{"=10/4","2,5"},
        {"=22*(( ))","#HATA"},{"=-2*3+10","4"},{"=topla(A1:A3)","20,925"},
        {"=B1/0","#SIFIR"},{"=1.9999999","2"},{"=0.5*0.5","0,25"},
    };
    sheet_reset(&input,',');
    for(int i=0;i<COUNT(tests);i++)assert(sheet_put(&input,i,0,tests[i][0]));
    sheet_calculate(&cache,&input);
    for(int i=0;i<COUNT(tests);i++)equals(i,0,tests[i][1]);
    sheet_shift(expr,"=TOPLA($A1:B$2)+$C$5",2,3);assert(!strcmp(expr,"=TOPLA($A3:E$2)+$C$5"));
    sheet_shift(expr,"=A1+Z256",0,-1);assert(!strcmp(expr,"=#REF!+Y256"));
    puts("Table: precedence, decimals, aggregates, cycles, reference errors and relative/absolute copy PASS");
}
static void csv(void){
    assert(sheet_read(&input,sample,strlen(sample),0));
    assert(input.rows==5&&input.cols==4&&input.delimiter==';');
    sheet_calculate(&cache,&input);equals(2,0,"Kalem \"HB\"");equals(3,0,"Uzun\nsatır");equals(4,3,"11,25");
    int n=sheet_write(&input,sheet_extent(&input),NULL,0,bytes,sizeof bytes);
    assert(n>=0&&sheet_read(&temp,bytes,n,0)&&!memcmp(&input,&temp,sizeof input));
    assert(sheet_write(&input,sheet_extent(&input),NULL,0,bytes,n)==-1);
    assert(sheet_sort(&dest,&cache,cells(1,0,3,3),1,false));
    sheet_calculate(&cache,&dest);
    equals(1,0,"Uzun\nsatır");equals(1,3,"0,25");equals(2,3,"9");equals(3,3,"2");equals(4,3,"11,25");
    assert(!strcmp(sheet_cell(&dest,1,3),"=B2*C2"));
    n=sheet_write(&dest,cells(1,0,3,3),NULL,'\t',bytes,sizeof bytes);
    assert(n>0&&sheet_read(&temp,bytes,n,'\t'));
    assert(sheet_alter(&input,&dest,cells(8,1,10,4),&temp,7,1));
    sheet_calculate(&cache,&input);equals(8,1,"Uzun\nsatır");equals(8,4,"0,25");equals(10,4,"2");
    assert(!sheet_alter(&input,&dest,cells(255,25,255,25),&temp,0,0));
    assert(sheet_alter(&dest,&input,cells(0,0,255,25),NULL,0,0));
    assert(!*sheet_cell(&dest,3,3));
    const char *bad[]={"\"a","a\"b","\"x\"z,1","a,\t,\001","a,\x80","a,\xc2",",,,,,,,,,,,,,,,,,,,,,,,,,,"};
    for(int i=0;i<COUNT(bad);i++)assert(!sheet_read(&input,bad[i],strlen(bad[i]),0));
    assert(!sheet_read(&input,"A\0B",3,0));
    assert(sheet_read(&input,"a,b,,\n\n",7,0)&&input.rows==2&&input.widths[0]==4);
    assert(sheet_read(&input,"",0,0));
    memset(bytes,'a',CELL_LIMIT+1);assert(!sheet_read(&input,bytes,CELL_LIMIT,0));
    memset(bytes,'\n',257);assert(!sheet_read(&input,bytes,257,0));
    puts("Table: BOM, embedded delimiters, newlines, CSV round trip, sort, paste and invalid input PASS");
}
int main(void){
    formulas();csv();
    int n=strlen(sample);
    for(int i=0;i<1200;i++){
        char test[384];memcpy(test,sample,n);
        test[rand()%n]=(char)rand();
        if(!sheet_read(&input,test,n,0))continue;
        sheet_calculate(&cache,&input);
        assert(sheet_write(&input,sheet_extent(&input),&cache,'\t',bytes,sizeof bytes)>=0);
        for(int y=0;y<input.rows;y++)for(int x=0;x<input.cols;x++){
            const char *v=sheet_cell(&input,y,x);
            if(*v=='=')sheet_shift(expr,v,-1,1);
        }
    }
    puts("Table: 1200 mutated UTF-8 CSV records PASS");
}
