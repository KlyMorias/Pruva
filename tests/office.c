#include "office.h"
#include "inside.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static OfficeResult input,output;
static u8 file[OFFICE_BYTES],encoded[OFFICE_BYTES];
static u64 arena[OFFICE_SCRATCH/8];
static CalcTable calc;
static int load(const char *name){
    FILE *f=fopen(name,"rb");assert(f);
    int n=fread(file,1,sizeof file,f);assert(n>0&&!fclose(f));return n;
}
static void write_all(const char *name,int n){
    assert(n>0);FILE *f=fopen(name,"wb");assert(f);
    assert(fwrite(encoded,1,n,f)==(size_t)n&&!fclose(f));
}
static int open_file(int n,int format,int sheet){
    return office_open(file,n,format,sheet,&input,arena,sizeof arena);
}
static u32 noise(void){
    static u32 state=967;
    state^=state<<13;state^=state>>17;state^=state<<5;return state;
}
static void check_xml(void){
    Xml x;char dest[16];
    const char *s="\xef\xbb\xbf<?xml version='1.0'?>\n<doc a:val='1&#x32;'><!-- ok --><w:t/>Ğ&amp;&lt;<![CDATA[<i>]]></doc>";
    xml_begin(&x,s,strlen(s));
    assert(xml_next(&x)==X_BEGIN&&xml_named(&x,"doc")&&xml_int(&x,"val",0)==12);
    assert(xml_next(&x)==X_BEGIN&&xml_named(&x,"t")&&xml_under(&x,"doc"));
    assert(xml_next(&x)==X_END&&xml_named(&x,"t"));
    assert(xml_next(&x)==X_TEXT&&xml_text(&x,dest,sizeof dest)==4&&!strcmp(dest,"Ğ&<"));
    assert(xml_next(&x)==X_TEXT&&xml_text(&x,dest,sizeof dest)==3&&!strcmp(dest,"<i>"));
    assert(xml_next(&x)==X_END&&xml_next(&x)==X_EOF);
    const char *bad[]={"<p>","<1/>","<w:t></t>","<a>!</a><q/>","<x val='x' val='y'/>","<x>bad\xc0\x80</x>",
        "<!DOCTYPE doc><x/>","<!DOCTYPE a [ <!ENTITY x 'word'> ]><a>&x;</a>","<x>#</x>junk","<a></a","<a t=\""};
    for(int i=0;i<COUNT(bad);i++){
        xml_begin(&x,bad[i],strlen(bad[i]));
        while(xml_next(&x)>0){}
        assert(x.kind==X_BAD);
    }
    char flat[512];
    for(int k=0;k<15000;k++){
        int n=noise()%COUNT(flat);
        for(int i=0;i<n;i++)flat[i]="<>/'&: ?=a-0129x;[]! \xff"[noise()%22];
        xml_begin(&x,flat,n);
        int steps=0;
        while(xml_next(&x)>0){
            assert(++steps<2*n);
            xml_attr(&x,"a",dest,sizeof dest);
            xml_text(&x,dest,sizeof dest);
        }
    }
}
static void check_edit(void){
    RichText *d=&input.rich;memset(d,0,sizeof *d);
    const char *a="Bir\nİkinci gün";
    assert(rich_insert(d,0,0,a,strlen(a),R_BOLD,P_TITLE));
    assert(!rich_insert(d,5,7,"x",1,0,0));
    assert(rich_valid(d)&&d->para[4]==0&&d->para[3]==P_TITLE);
    rich_paragraph(d,4,4,P_ALIGN,P_RIGHT);
    rich_style(d,4,6,R_BOLD|R_MARK,R_MARK);
    assert(rich_valid(d)&&d->run[5]==R_MARK&&d->para[d->length]==P_RIGHT);
    assert(rich_insert(d,3,4,"",0,0,P_HEAD));
    assert(!strcmp(d->text,"Birİkinci gün")&&rich_valid(d));
    d->run[3]=R_FLAGS;assert(!rich_valid(d));d->run[3]=d->run[4];
    assert(rich_valid(d));
    for(int i=0;i<6000;i++){
        static const char *words[]={"Pruva","İ","Şehir","\t","\n\n","","a","\v","Çığ\nSahil","…"};
        int a=noise()%(d->length+1),b=noise()%(d->length+1);
        while(a&&(d->text[a]&0xc0)==0x80)a--;
        while(b&&(d->text[b]&0xc0)==0x80)b--;
        const char *s=words[noise()%COUNT(words)];
        int l=min(a,b),r=max(a,b);
        assert(rich_insert(d,l,r,s,strlen(s),noise()&31,d->para[l]));
        rich_paragraph(d,l,l,P_STYLE,noise()%5);
        assert(rich_valid(d));
    }
}
static void check_grammar(void){
    char dest[CELL_LIMIT];
    assert(office_expression("=TOPLA(A2:$B$9)",dest,true,true)&&!strcmp(dest,"of:=SUM([.A2:.$B$9])"));
    assert(office_expression("of:=SUM([.C2:.D9])",dest,true,false)&&!strcmp(dest,"=SUM(C2:D9)"));
    const char *bad[]={"WEBSERVICE(A1)","A257*2","'!A1","$AA1","SUM([other]A2:B4)",
        "1+2|link","[Book.xlsx]Sheet!A2","HYPERLINK(\"file:\")","IF(B1,2,0)"};
    for(int i=0;i<COUNT(bad);i++)assert(!office_expression(bad[i],dest,false,false));
}
static void word(void){
    int n=load("source.docx");
    assert(open_file(n,OFFICE_DOCX,0)==OFFICE_OK);
    assert(rich_valid(&input.rich)&&input.flags&OFFICE_TABLES);
    RichText *d=&input.rich;
    assert(!strcmp(d->text,"Pruva & İzmir\nÇalışma <dosyası> kalın ve eğik\nİlk satır\nAlan\tTutar\nYol\t145,00"));
    assert((d->para[0]&P_STYLE)==P_TITLE);
    int k=strstr(d->text,"kalın")-d->text;
    assert(d->run[k]&R_BOLD);
    assert(d->run[strstr(d->text,"eğik")-d->text]&R_ITALIC);
    rich_style(d,0,k-1,R_BOLD,0);
    rich_style(d,0,1,R_BOLD,R_BOLD);
    rich_style(d,k,k+6,R_FG|R_MARK|R_UNDERLINE,(3<<6)|R_MARK|R_UNDERLINE);
    const char *s="\n\nÇok  boşluk   & özel\vAlt satır\t✓";
    assert(rich_insert(d,d->length,d->length,s,strlen(s),R_ITALIC|R_BOLD|R_STRIKE|rich_point(16),0));
    rich_paragraph(d,d->length,d->length,P_STYLE|P_ALIGN,P_SUBHEAD|P_RIGHT);
    for(int format=OFFICE_DOCX;format<=OFFICE_ODT;format++){
        u32 written=office_document(d,format,encoded,sizeof encoded);
        write_all(format==OFFICE_DOCX?"result.docx":"result.odt",written);
        assert(!office_document(d,format,encoded,16));
        assert(office_open(encoded,written,format,0,&output,arena,sizeof arena)==OFFICE_OK);
        assert(!strcmp(d->text,output.rich.text)&&rich_valid(&output.rich));
        assert(output.rich.run[k]==d->run[k]);
        assert((output.rich.run[0]&R_BOLD)&&!(output.rich.run[1]&R_BOLD));
        assert((output.rich.para[d->length]&(P_STYLE|P_ALIGN))==(P_SUBHEAD|P_RIGHT));
        assert(output.rich.para[strstr(d->text,"İlk satır")-d->text]&P_BULLET);
    }
    memset(d,0,sizeof *d);
    for(int i=0;i<OFFICE_STYLE_LIMIT;i++)assert(rich_append(d,"x",1,i,0));
    assert(!office_document(d,OFFICE_ODT,encoded,sizeof encoded));
    assert(office_document(d,OFFICE_DOCX,encoded,sizeof encoded)>0);
    assert(open_file(n,OFFICE_DOCX,1)==OFFICE_OK);
    for(int i=0;i<4;i++){
        const char *names[]={"badxml.docx","entity.docx","huge.docx","nested.docx"};
        n=load(names[i]);assert(open_file(n,OFFICE_DOCX,0)!=OFFICE_OK);
    }
    n=load("source.odt");
    assert(open_file(n,OFFICE_ODT,0)==0&&!strcmp(input.rich.text,"Önsöz\nMavi  kıyı & ışık"));
    assert(input.rich.run[8]&R_BOLD);
}
static void workbook(void){
    int n=load("shared.xlsx");
    assert(!open_file(n,OFFICE_XLSX,0));
    assert(input.flags&OFFICE_FORMULAS);
    assert(!strcmp(sheet_cell(&input.grid,2,3),"20"));
    assert(!open_file(n,OFFICE_XLSX,1));
    assert(!strcmp(sheet_cell(&input.grid,1,0),"'=Başlık"));
    n=load("source.ods");assert(!open_file(n,OFFICE_ODS,0));
    assert(!strcmp(sheet_cell(&input.grid,0,1),"=SUM(A2:A3)")&&!strcmp(sheet_cell(&input.grid,2,0),"11"));
    n=load("source.xlsx");
    assert(!open_file(n,OFFICE_XLSX,1)&&!strcmp(input.names[1],"İzmir")&&
           !strcmp(sheet_cell(&input.grid,0,1),"Örnek & test"));
    assert(!open_file(n,OFFICE_XLSX,0)&&input.count==2);
    Sheet *s=&input.grid;
    assert(!strcmp(sheet_cell(s,1,2),"2026-04-23 20:15:00"));
    assert(!strcmp(sheet_cell(s,2,2),"2024-02-29"));
    assert(!strcmp(sheet_cell(s,3,1),"=SUM(B2:B3)"));
    assert(sheet_put(s,4,2,"'=<test>")&&sheet_put(s,5,0,"İstanbul  &  İzmir")&&sheet_put(s,5,1,"=ORTALAMA(B2:B3)"));
    sheet_calculate(&calc,s);
    assert(sheet_value(&calc,3,1).number==52);
    for(int f=OFFICE_XLSX;f<=OFFICE_ODS;f++){
        int written=office_workbook(&calc,f,encoded,sizeof encoded);
        write_all(f==OFFICE_XLSX?"result.xlsx":"result.ods",written);
        assert(!office_open(encoded,written,f,0,&output,arena,sizeof arena));
        assert(!strcmp(sheet_cell(&output.grid,3,1),"=SUM(B2:B3)"));
        assert(!strcmp(sheet_cell(&output.grid,4,2),"'=<test>"));
        assert(!strcmp(sheet_cell(&output.grid,5,1),"=AVERAGE(B2:B3)"));
        assert(!strcmp(sheet_cell(&output.grid,5,0),"İstanbul  &  İzmir"));
    }
    n=load("external.xlsx");assert(open_file(n,OFFICE_XLSX,0)!=0);
}
int main(void){
    check_xml();check_edit();check_grammar();word();workbook();
    puts("Office XML, edits, formulas, DOCX, ODT, XLSX and ODS passed");
    return 0;
}
