/* Write minimal, interoperable packages. Metadata deliberately omits
 * user names and paths. No linked assets or embedded executable parts. */
#include "inside.h"
#define XML "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
#define REL "http://schemas.openxmlformats.org/officeDocument/2006/relationships"
#define PKG "http://schemas.openxmlformats.org/package/2006/relationships"
#define CONTENT "application/vnd.openxmlformats-officedocument."
#define WORD "http://schemas.openxmlformats.org/wordprocessingml/2006/main"
#define EXCEL "http://schemas.openxmlformats.org/spreadsheetml/2006/main"
#define ODF "urn:oasis:names:tc:opendocument:xmlns:"
#define MIME "application/vnd.oasis.opendocument."
#define ODF_NS " xmlns:office=\"" ODF "office:1.0\" xmlns:style=\"" ODF "style:1.0\" xmlns:text=\"" ODF "text:1.0\" xmlns:fo=\"" ODF "xsl-fo-compatible:1.0\" xmlns:table=\"" ODF "table:1.0\" xmlns:of=\"" ODF "of:1.2\" office:version=\"1.2\""
typedef struct {
    ZipIndex index;
    const u8 *content[16];
    u32 used,limit;
    bool failed;
    char data[];
} Package;
static Package *create(int cap){
    Package *p=page_acquire(sizeof *p+cap);
    if(p){
        memset(p,0,sizeof *p);
        p->limit=cap;
    }
    return p;
}
static const u8 *source(void *context,int i){return ((Package*)context)->content[i];}
static u32 publish(Package *p,u8 *dst,u32 cap){
    u32 n=0;
    if(!p->failed&&!zip_pack(&p->index,source,p,dst,cap))n=p->index.bytes;
    page_release(p);return n;
}
static void begin(Package *p,const char *path){
    if(p->failed||p->index.count>=COUNT(p->content)){p->failed=true;return;}
    int i=p->index.count++;
    ZipEntry *e=p->index.entries+i;
    COPY(e->path,path);e->date=((2026-1980)<<9)|(12<<5)|1;
    p->content[i]=(const u8*)p->data+p->used;
}
static void raw(Package *p,const char *s,size_t n){
    if(p->failed||n>p->limit-p->used||!p->index.count){p->failed=true;return;}
    memcpy(p->data+p->used,s,n);p->used+=n;
    p->index.entries[p->index.count-1].size+=n;
}
static void put(Package *p,const char *s){raw(p,s,strlen(s));}
static void emit(Package *p,const char *spec,...) __attribute__((format(printf,2,3)));
static void emit(Package *p,const char *spec,...){
    char tmp[512];va_list va;
    va_start(va,spec);int n=vfmt(tmp,sizeof tmp,spec,va);va_end(va);
    if(n<0||n>=COUNT(tmp)-1){p->failed=true;return;}
    raw(p,tmp,n);
}
static void element(Package *p,const char *path,const char *s){begin(p,path);put(p,s);}
static void escaped(Package *p,const char *s,int n,bool odt){
    int a=0;
    for(int i=0;i<n&&!p->failed;){
        char ch=s[i];
        int end=i+1;
        const char *tag=NULL;
        if(ch=='<')tag="&lt;";
        else if(ch=='>')tag="&gt;";
        else if(ch=='&')tag="&amp;";
        else if(ch=='"')tag="&quot;";
        else if(ch=='\t')tag=odt?"<text:tab/>":"&#9;";
        else if(ch=='\n'||ch=='\v')tag=odt?"<text:line-break/>":"&#10;";
        else if(ch==' '&&odt){
            raw(p,s+a,i-a);
            while(end<n&&s[end]==' ')end++;
            emit(p,"<text:s text:c=\"%d\"/>",end-i);a=end;
        }
        if(tag){raw(p,s+a,i-a);put(p,tag);a=end;}
        i=end;
    }
    raw(p,s+a,n-a);
}
static void package(Package *p,bool grid,bool odf){
    if(odf){
        const char *mime=grid?MIME "spreadsheet":MIME "text";
        element(p,"mimetype",mime);
        element(p,"META-INF/manifest.xml",XML "<manifest:manifest xmlns:manifest=\"" ODF "manifest:1.0\" manifest:version=\"1.2\">");
        emit(p,"<manifest:file-entry manifest:media-type=\"%s\" manifest:full-path=\"/\" manifest:version=\"1.2\"/>",mime);
        put(p,"<manifest:file-entry manifest:media-type=\"text/xml\" manifest:full-path=\"content.xml\"/></manifest:manifest>");
        element(p,"content.xml",XML "<office:document-content" ODF_NS ">");
        return;
    }
    element(p,"[Content_Types].xml",XML
        "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
        "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
        "<Default Extension=\"xml\" ContentType=\"application/xml\"/>");
    if(grid)put(p,
        "<Override PartName=\"/xl/workbook.xml\" ContentType=\"" CONTENT "spreadsheetml.sheet.main+xml\"/>"
        "<Override PartName=\"/xl/worksheets/sheet1.xml\" ContentType=\"" CONTENT "spreadsheetml.worksheet+xml\"/>");
    else put(p,
        "<Override PartName=\"/word/document.xml\" ContentType=\"" CONTENT "wordprocessingml.document.main+xml\"/>"
        "<Override PartName=\"/word/numbering.xml\" ContentType=\"" CONTENT "wordprocessingml.numbering+xml\"/>"
        "<Override PartName=\"/word/styles.xml\" ContentType=\"" CONTENT "wordprocessingml.styles+xml\"/>");
    put(p,"</Types>");
    element(p,"_rels/.rels",XML "<Relationships xmlns=\"" PKG "\">");
    emit(p,"<Relationship Id=\"rId1\" Type=\"" REL "/officeDocument\" Target=\"%s\"/></Relationships>",
         grid?"xl/workbook.xml":"word/document.xml");
}
static const char *const styles[]={"Normal","Title","Heading1","Heading2","Quote"};
static const char *const odf_styles[]={"Standard","Title","Heading_20_1","Heading_20_2","Quotations"};
static void docx_header(Package *p){
    element(p,"word/_rels/document.xml.rels",XML "<Relationships xmlns=\"" PKG "\">"
        "<Relationship Id=\"rId1\" Type=\"" REL "/styles\" Target=\"styles.xml\"/>"
        "<Relationship Id=\"rId2\" Type=\"" REL "/numbering\" Target=\"numbering.xml\"/>"
        "</Relationships>");
    element(p,"word/styles.xml",XML "<w:styles xmlns:w=\"" WORD "\">");
    int sizes[]={22,52,40,32,24};
    for(int i=0;i<COUNT(styles);i++){
        emit(p,"<w:style w:type=\"paragraph\"%s w:styleId=\"%s\"><w:name w:val=\"%s\"/>",
             i?"":" w:default=\"1\"",styles[i],styles[i]);
        if(i)put(p,"<w:basedOn w:val=\"Normal\"/>");
        put(p,"<w:next w:val=\"Normal\"/><w:qFormat/><w:pPr>");
        emit(p,"<w:spacing w:before=\"%d\" w:after=\"%d\" w:line=\"304\" w:lineRule=\"auto\"/>",i?200:0,i?160:90);
        if(i==P_QUOTE)put(p,"<w:ind w:left=\"360\"/>");
        if(i==P_HEAD||i==P_SUBHEAD)emit(p,"<w:outlineLvl w:val=\"%d\"/>",i-P_HEAD);
        put(p,"</w:pPr><w:rPr><w:rFonts w:ascii=\"Arial\" w:hAnsi=\"Arial\"/>");
        if(i==P_QUOTE)put(p,"<w:i/>");
        else if(i)put(p,"<w:b/>");
        emit(p,"<w:color w:val=\"%s\"/><w:sz w:val=\"%d\"/></w:rPr></w:style>",
             i==P_QUOTE?"526075":"172435",sizes[i]);
    }
    put(p,"</w:styles>");
    element(p,"word/numbering.xml",XML "<w:numbering xmlns:w=\"" WORD "\">");
    for(int i=1;i<=2;i++){
        emit(p,"<w:abstractNum w:abstractNumId=\"%d\"><w:multiLevelType w:val=\"singleLevel\"/>"
          "<w:lvl w:ilvl=\"0\"><w:start w:val=\"1\"/><w:numFmt w:val=\"%s\"/><w:lvlText w:val=\"%s\"/>"
          "<w:lvlJc w:val=\"left\"/><w:pPr><w:ind w:left=\"600\" w:hanging=\"360\"/></w:pPr></w:lvl></w:abstractNum>",
          i,i==1?"bullet":"decimal",i==1?"•":"%1.");
    }
    for(int i=1;i<=2;i++)emit(p,"<w:num w:numId=\"%d\"><w:abstractNumId w:val=\"%d\"/></w:num>",i,i);
    put(p,"</w:numbering>");
    element(p,"word/document.xml",XML "<w:document xmlns:w=\"" WORD "\"><w:body>");
}
static void word_run(Package *p,int style,const char *s,int bytes){
    put(p,"<w:r>");
    if(style){
        put(p,"<w:rPr>");
        if(style&R_CODE)put(p,"<w:rFonts w:ascii=\"Courier New\" w:hAnsi=\"Courier New\"/>");
        if(style&R_BOLD)put(p,"<w:b/>");
        if(style&R_ITALIC)put(p,"<w:i/>");
        if(style&R_STRIKE)put(p,"<w:strike/>");
        if(style&R_FG)emit(p,"<w:color w:val=\"%06X\"/>",rich_palette[rich_color(style)]);
        if(style&R_SIZE)emit(p,"<w:sz w:val=\"%d\"/>",2*rich_points[rich_size(style)]);
        if(style&R_MARK)put(p,"<w:highlight w:val=\"yellow\"/>");
        if(style&R_UNDERLINE)put(p,"<w:u w:val=\"single\"/>");
        put(p,"</w:rPr>");
    }
    for(int i=0;i<bytes;){
        int begin=i;
        while(i<bytes&&s[i]!='\t'&&s[i]!='\v')i++;
        if(begin<i){
            put(p,"<w:t xml:space=\"preserve\">");escaped(p,s+begin,i-begin,false);put(p,"</w:t>");
        }
        if(i<bytes)put(p,s[i++]=='\t'?"<w:tab/>":"<w:br/>");
    }
    put(p,"</w:r>");
}
static const char *alignment(int mode){
    return mode&P_CENTER?"center":mode&P_RIGHT?"right":"left";
}
static void word_xml(Package *p,const RichText *d){
    docx_header(p);
    for(int pos=0;pos<=d->length&&!p->failed;){
        int m=d->para[pos],end=rich_end(d,pos);
        emit(p,"<w:p><w:pPr><w:pStyle w:val=\"%s\"/>",styles[m&P_STYLE]);
        if(m&P_BREAK)put(p,"<w:pageBreakBefore/>");
        if(m&P_LIST)emit(p,"<w:numPr><w:ilvl w:val=\"0\"/><w:numId w:val=\"%d\"/></w:numPr>",m&P_NUMBER?2:1);
        if(m&P_ALIGN)emit(p,"<w:jc w:val=\"%s\"/>",alignment(m));
        put(p,"</w:pPr>");
        while(pos<end){
            int start=pos,style=d->run[pos];
            while(pos<end&&d->run[pos]==style)pos++;
            word_run(p,style,d->text+start,pos-start);
        }
        put(p,"</w:p>");pos++;
    }
    put(p,"<w:sectPr><w:pgSz w:w=\"11906\" w:h=\"16838\"/><w:pgMar w:top=\"1260\" w:right=\"1260\" w:bottom=\"1260\" w:left=\"1260\" w:header=\"640\" w:footer=\"640\" w:gutter=\"0\"/></w:sectPr></w:body></w:document>");
}
static void odt_character(Package *p,int s){
    emit(p,"<style:style style:name=\"T%d\" style:family=\"text\"><style:text-properties",s);
    if(s&R_BOLD)put(p," fo:font-weight=\"bold\"");
    if(s&R_ITALIC)put(p," fo:font-style=\"italic\"");
    if(s&R_STRIKE)put(p," style:text-line-through-style=\"solid\"");
    if(s&R_MARK)put(p," fo:background-color=\"#FFF07A\"");
    if(s&R_UNDERLINE)put(p," style:text-underline-style=\"solid\"");
    if(s&R_CODE)put(p," style:font-name=\"Courier New\" fo:font-family=\"Courier New\"");
    if(s&R_FG)emit(p," fo:color=\"#%06X\"",rich_palette[rich_color(s)]);
    if(s&R_SIZE)emit(p," fo:font-size=\"%dpt\"",rich_points[rich_size(s)]);
    put(p,"/></style:style>");
}
static void odt_para(Package *p,int mode){
    int cls=mode&P_STYLE;
    static const int size[]={11,26,20,16,12};
    emit(p,"<style:style style:name=\"P%d\" style:family=\"paragraph\" style:parent-style-name=\"%s\">"
        "<style:paragraph-properties fo:text-align=\"%s\" fo:margin-bottom=\"0.20cm\" fo:line-height=\"132%%\"%s/>",
        mode,odf_styles[cls],alignment(mode),mode&P_BREAK?" fo:break-before=\"page\"":"");
    emit(p,"<style:text-properties fo:font-size=\"%dpt\"%s/></style:style>",size[cls],
        !cls?"":cls==P_QUOTE?" fo:font-style=\"italic\"":" fo:font-weight=\"bold\"");
}
static void open_text(Package *p,const RichText *d){
    u8 used[1+(R_FLAGS/8)]={0},paragraph[256]={0};
    put(p,"<office:automatic-styles>"
        "<text:list-style style:name=\"B\"><text:list-level-style-bullet text:level=\"1\" text:bullet-char=\"•\"><style:list-level-properties text:space-before=\"0.38cm\" text:min-label-width=\"0.52cm\"/></text:list-level-style-bullet></text:list-style>"
        "<text:list-style style:name=\"N\"><text:list-level-style-number text:level=\"1\" style:num-format=\"1\" style:num-suffix=\".\"><style:list-level-properties text:space-before=\"0.38cm\" text:min-label-width=\"0.52cm\"/></text:list-level-style-number></text:list-style>");
    int styles=2; /* Reserve both list styles. */
    for(int i=0;i<=d->length;i++){
        int mode=d->para[i],s=d->run[i];
        styles+=!paragraph[mode]+(s&&!(used[s>>3]&(1<<(s&7))));
        if(styles>OFFICE_STYLE_LIMIT){p->failed=true;return;}
        if(!paragraph[mode]){odt_para(p,mode);paragraph[mode]=1;}
        if(s&&!(used[s>>3]&(1<<(s&7)))){odt_character(p,s);used[s>>3]|=1<<(s&7);}
    }
    put(p,"</office:automatic-styles><office:body><office:text>");
    int list=0;
    for(int pos=0;pos<=d->length&&!p->failed;){
        int m=d->para[pos],end=rich_end(d,pos),cls=m&P_STYLE;
        if(list!=(m&P_LIST)){
            if(list)put(p,"</text:list>");
            list=m&P_LIST;
            if(list)emit(p,"<text:list text:style-name=\"%s\">",list==P_NUMBER?"N":"B");
        }
        if(list)put(p,"<text:list-item>");
        bool h=cls==P_HEAD||cls==P_SUBHEAD;
        if(h)emit(p,"<text:h text:outline-level=\"%d\" text:style-name=\"P%d\">",cls==P_HEAD?1:2,m);
        else emit(p,"<text:p text:style-name=\"P%d\">",m);
        while(pos<end){
            int start=pos,s=d->run[pos];
            while(pos<end&&d->run[pos]==s)pos++;
            if(s)emit(p,"<text:span text:style-name=\"T%d\">",s);
            escaped(p,d->text+start,pos-start,true);
            if(s)put(p,"</text:span>");
        }
        put(p,h?"</text:h>":"</text:p>");
        if(list)put(p,"</text:list-item>");
        pos++;
    }
    if(list)put(p,"</text:list>");
    put(p,"</office:text></office:body></office:document-content>");
}
u32 office_document(const RichText *d,int format,u8 *dst,u32 capacity){
    if((format!=OFFICE_DOCX&&format!=OFFICE_ODT)||!rich_valid(d)||!dst||!capacity)return 0;
    Package *p=create(min(OFFICE_BYTES,65536+d->length*128));
    if(!p)return 0;
    bool odf=format==OFFICE_ODT;
    package(p,false,odf);
    if(odf)open_text(p,d);else word_xml(p,d);
    u32 n=publish(p,dst,capacity);
    return n;
}
/* Measure formatted text, never the underlying formula. Use the widest
 * line and leave room for fallback fonts when opening on another system. */
static int column_width(CalcTable *table,int col){
    int widest=0;
    for(int row=0;row<table->data->rows;row++){
        char tmp[CELL_LIMIT];
        const char *s=sheet_display(table,row,col,tmp,sizeof tmp);
        int line=0;
        while(*s&&line<46){
            u32 c=utf8_next(&s);
            if(c=='\n')line=0;
            else if(c=='\t')line+=4;
            else line+=c>=0x2e80||c=='M'||c=='W'?2:1;
            widest=max(widest,line);
        }
    }
    return clamp(widest+3,13,48);
}
static void grid_header(Package *p,bool odf,CalcTable *table){
    int cols=table->data->cols;
    if(odf){
        put(p,"<office:automatic-styles>");
        for(int col=0;col<cols;col++)
            emit(p,"<style:style style:name=\"C%d\" style:family=\"table-column\">"
                "<style:table-column-properties style:column-width=\"%dmm\"/></style:style>",
                col,(column_width(table,col)*23+9)/10);
        put(p,"</office:automatic-styles><office:body><office:spreadsheet><table:table table:name=\"Sayfa 1\">");
        for(int col=0;col<cols;col++)emit(p,"<table:table-column table:style-name=\"C%d\"/>",col);
        return;
    }
    element(p,"xl/workbook.xml",XML "<workbook xmlns=\"" EXCEL "\" xmlns:r=\"" REL "\">"
        "<sheets><sheet name=\"Sayfa 1\" sheetId=\"1\" r:id=\"rId1\"/></sheets>"
        "<calcPr calcId=\"191029\" fullCalcOnLoad=\"1\"/></workbook>");
    element(p,"xl/_rels/workbook.xml.rels",XML "<Relationships xmlns=\"" PKG "\">"
        "<Relationship Id=\"rId1\" Type=\"" REL "/worksheet\" Target=\"worksheets/sheet1.xml\"/>"
        "</Relationships>");
    element(p,"xl/worksheets/sheet1.xml",XML "<worksheet xmlns=\"" EXCEL "\">"
        "<sheetFormatPr defaultColWidth=\"18\" defaultRowHeight=\"16\"/>");
    if(cols){
        put(p,"<cols>");
        for(int col=0;col<cols;col++)
            emit(p,"<col min=\"%d\" max=\"%d\" width=\"%d\" customWidth=\"1\"/>",
                col+1,col+1,column_width(table,col));
        put(p,"</cols>");
    }
    put(p,"<sheetData>");
}
static void grid_cell(Package *p,CalcTable *table,int y,int x,bool odf){
    const char *value=sheet_cell(table->data,y,x);
    if(!*value){if(odf)put(p,"<table:table-cell/>");return;}
    char formula[CELL_LIMIT],number[CELL_LIMIT];
    Value v=sheet_value(table,y,x);
    bool numeric=v.kind==V_NUMBER;
    bool expr=numeric&&*value=='='&&office_expression(value,formula,odf,true);
    if(numeric){
        /* Keep literal decimals intact. Formula caches use the same six
         * decimal places as the on-screen value. */
        if(*value!='='&&!strchr(value,'%')&&!strchr(value,' ')&&!strchr(value,'\t'))
            COPY(number,value);
        else sheet_format(v.number,number,sizeof number);
        for(char *a=number;*a;a++)if(*a==',')*a='.';
        value=number;
    }else if(*value=='\'')value++;
    if(odf){
        put(p,"<table:table-cell ");
        if(expr){put(p,"table:formula=\"");escaped(p,formula,strlen(formula),false);put(p,"\" ");}
        if(numeric)emit(p,"office:value-type=\"float\" office:value=\"%s\"",number);
        else put(p,"office:value-type=\"string\"");
        put(p,"><text:p>");escaped(p,value,strlen(value),true);put(p,"</text:p></table:table-cell>");
    }else{
        emit(p,"<c r=\"%c%d\" t=\"%s\">",'A'+x,y+1,numeric?"n":"inlineStr");
        if(expr){put(p,"<f>");escaped(p,formula,strlen(formula),false);put(p,"</f>");}
        put(p,numeric?"<v>":"<is><t xml:space=\"preserve\">");
        escaped(p,value,strlen(value),false);
        put(p,numeric?"</v></c>":"</t></is></c>");
    }
}
u32 office_workbook(CalcTable *table,int format,u8 *dst,u32 capacity){
    if(!table||!table->data||!dst||!capacity||(format!=OFFICE_XLSX&&format!=OFFICE_ODS))return 0;
    bool odf=format==OFFICE_ODS;
    const Sheet *s=table->data;
    if(s->rows<0||s->rows>SHEET_ROWS||s->cols<0||s->cols>SHEET_COLS)return 0;
    Package *p=create(min(OFFICE_BYTES,65536+256*s->rows*max(1,s->cols)+s->used*6));
    if(!p)return 0;
    package(p,true,odf);grid_header(p,odf,table);
    for(int y=0;y<s->rows&&!p->failed;y++){
        if(odf)put(p,"<table:table-row>");else emit(p,"<row r=\"%d\">",y+1);
        for(int x=0;x<s->cols;x++)grid_cell(p,table,y,x,odf);
        put(p,odf?"</table:table-row>":"</row>");
    }
    put(p,odf?"</table:table></office:spreadsheet></office:body></office:document-content>":"</sheetData></worksheet>");
    return publish(p,dst,capacity);
}
