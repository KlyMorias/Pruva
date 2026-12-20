/* Export in the freestanding kernel's own format code. Only I/O is hosted. */
#include "print.h"
#include <stdio.h>
#include <assert.h>
#include <stdlib.h>
static void save(Publication *p,const char *folder,const char *leaf){
    assert(p->bytes&&p->pages&&!p->substituted);
    char file[300];snprintf(file,sizeof file,"%s/%s.pdf",folder,leaf);
    FILE *f=fopen(file,"wb");assert(f);
    assert(fwrite(p->output,1,p->bytes,f)==p->bytes&&!fclose(f));
    printf("%s: %u bytes, %u pages\n",leaf,p->bytes,p->pages);
}
static CalcTable table;
static Sheet sheet;
static char text[42000];
static u32 image[271][465];
int main(int argc,char **argv){
    assert(argc==3);
    FILE *f=fopen(argv[1],"rb");assert(f);
    fseek(f,0,SEEK_END);u32 n=ftell(f);rewind(f);
    u8 *font=malloc(n);assert(fread(font,1,n,f)==n&&!fclose(f));
    Publication p={.font=font,.font_bytes=n,.output=malloc(8<<20),.capacity=8<<20};
    for(int i=0;i<142;i++){
        char row[160];
        FMT(row,"%d. Şişli, Çeşme ve İzmir kıyısı  •  Işık, yağmur, özgürlük.  115 ₺\r\n",i+1);
        strcat(text,row);
    }
    strcat(text,"(Türkçe) /Title >>\nendstream\nendobj\n<abcd> %%EOF\nSon satır");
    const char *title="Martı (1) / Kıyı";
    assert(publish_text(&p,title,text));save(&p,argv[2],"note");
    u32 limit=p.bytes;p.capacity=limit-1;
    assert(!publish_text(&p,title,text)&&!p.bytes);
    p.capacity=limit;
    assert(publish_text(&p,title,text)&&p.bytes==limit);
    p.capacity=8<<20;
    assert(publish_text(&p,"Boş sayfa",""));save(&p,argv[2],"empty");
    sheet_reset(&sheet,',');
    for(int i=0;i<53;i++){
        char s[28];FMT(s,"Kayıt %d",i+1);
        assert(sheet_put(&sheet,i,0,s)&&sheet_put(&sheet,i,1,"143")&&sheet_put(&sheet,i,2,"70"));
    }
    assert(sheet_put(&sheet,0,3,"=B1+C1")&&sheet_put(&sheet,1,6,"Çok satırlı\nİkinci satır")&&
           sheet_put(&sheet,52,7,"Tablo sonu"));
    sheet_calculate(&table,&sheet);
    assert(publish_cells(&p,"Özet",&table,cells(0,0,52,7)));
    save(&p,argv[2],"table");
    for(int i=0;i<271;i++)for(int j=0;j<465;j++)
        image[i][j]=(i&255)<<16|(j&255)<<8|((i+j)&255);
    assert(publish_image(&p,"Gün ışığı",&image[0][0],465,271));save(&p,argv[2],"picture");
    assert(!publish_image(&p,"",NULL,2,1));
    assert(!publish_cells(&p,"",&table,cells(-1,2,0,4)));
    assert(!publish_text(&p,"",NULL));
    RichText *doc=calloc(1,sizeof *doc);assert(doc);
    const char *heading="İzmir’den notlar\n";
    const char *intro="Vapur saati 17.45. Yönümüz batı.\n";
    const char *line="Çiğli, İzmir ve Çeşme\n";
    const char *end="Yeni sayfa";
    assert(rich_append(doc,heading,strlen(heading),0,P_TITLE));
    int a=doc->length;
    assert(rich_append(doc,intro,strlen(intro),0,0));
    rich_style(doc,a,a+5,R_FLAGS,R_BOLD|R_MARK|R_UNDERLINE|(2<<6));
    assert(rich_append(doc,line,strlen(line),R_ITALIC,P_BULLET));
    assert(rich_append(doc,line,strlen(line),R_ITALIC,P_BULLET));
    assert(rich_append(doc,end,strlen(end),0,P_HEAD|P_RIGHT|P_BREAK));
    assert(publish_rich(&p,"Defter",doc));save(&p,argv[2],"rich");
    assert(p.pages==2);
    memset(doc->text,'\n',RICH_CAP-1);doc->length=RICH_CAP-1;
    assert(!publish_rich(&p,"Çok sayfa",doc));
    free(doc);
    free(p.output);free(font);
}
