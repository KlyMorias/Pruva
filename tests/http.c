/* Hosted parser tests. Network traffic is covered in net.py under QEMU. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "reader.h"
#include "ipv4.h"
static char packet[REPLY_LIMIT+1];
static Response res;
static Article doc;
static void simulate(const char *reply, ParseResult result){
    int len=strlen(reply);
    for(int step=1;step<=len+7;step+=3){
        memset(&res,0,sizeof(res));
        Frame f={.bytes=packet};
        ParseResult r=RESP_MORE;
        for(int i=0;i<len&&r==RESP_MORE;i+=step){
            int n=min(step,len-i);
            memcpy(packet+i,reply+i,n);f.used+=n;
            r=parse_response(&f,&res,false);
        }
        if(r==RESP_MORE)r=parse_response(&f,&res,true);
        assert(r==result);
        if(r==RESP_DONE)assert(res.length==(int)strlen(res.body));
    }
}
static void check_forms(void){
    res=(Response){.html=true};
    assert(parse_url(&res.addr,"https://site.test:8443/kategori/index?q=old"));
    res.body="<title>Kıyı</title><h1>Bul</h1><FORM METHOD=get action='../ara?x=42'>"
             "<input type=hidden name='lang' value='tr&amp;az'>"
             "<input name=q type=search required placeholder='Şehir'>"
             "<input disabled name=ignore value=evet><input type=checkbox name='tam' checked>"
             "<input type=radio name=r value='üst' required>"
             "<input name=r type=radio value='alt' checked>"
             "<select name='yıl'><option value='25'>2025<option selected>2026</select>"
             "<button name='t' value='0'>Bul</button><input type=submit name=t value=1></FORM>";
    read_article(&doc,&res);
    assert(doc.forms==1&&doc.fields==9&&doc.choices==2&&doc.form[1].valid);
    assert(!web_field_active(&doc,1)&&!web_field_active(&doc,2)&&web_field_active(&doc,3));
    char draft[URL_SIZE],saved[256];int missing;
    assert(web_form_request(&doc,&res.addr,3,draft,&missing)==FORM_REQUIRED&&missing==3&&!*draft);
    COPY(doc.field[3].value,"Çeşme + İzmir");
    assert(web_form_request(&doc,&res.addr,3,draft,&missing)==FORM_OK);
    assert(!strcmp(draft,"https://site.test:8443/ara?lang=tr%26az&q=%C3%87e%C5%9Fme+%2B+%C4%B0zmir&tam=on&r=alt&y%C4%B1l=2026&t=0"));
    web_field_toggle(&doc,4,1);web_field_toggle(&doc,5,1);web_field_toggle(&doc,7,-1);
    assert(web_form_request(&doc,&res.addr,9,draft,&missing)==FORM_OK);
    assert(strstr(draft,"&r=%C3%BCst&y%C4%B1l=25&t=1")&&!strstr(draft,"&tam="));
    assert(article_text(&doc,saved,sizeof saved)==3&&!strcmp(saved,"Bul"));
    memset(doc.field[3].value,'&',255);doc.field[3].value[255]=0;
    assert(web_form_request(&doc,&res.addr,3,draft,&missing)==FORM_LENGTH&&!*draft);
    const char *invalid[]={
        "<form action='//other.test:8443'><input name=q></form>",
        "<form action='https://site.test/'><input name=q></form>",
        "<form action='http://site.test:8443/'><input name=q></form>",
        "<form method=post><input name=q></form>",
        "<form><input name=q><input type=password name=p></form>",
        "<form><input name=q><input type=file></form>",
        "<form><input name=q><button formaction=/different>Go</button></form>",
        "<form><input name=q><button formmethod=post>Go</button></form>",
        "<form><input name=q><select name=empty></select></form>",
        "<form><input name=q><form></form></form>","<form><input name=q>",
        "<form><input name=q><textarea name=t>ignored</textarea></form>",
        "<form><input name=q><input type='text-that-is-unreasonably-long'></form>",
        "<form action='javascript:alert(1)'><input name=q></form>"
    };
    for(int i=0;i<COUNT(invalid);i++){
        res.body=(char*)invalid[i];read_article(&doc,&res);
        for(int j=0;j<=doc.fields;j++){
            assert(!web_field_active(&doc,j));
            assert(web_form_request(&doc,&res.addr,j,draft,&missing)==FORM_BLOCKED&&!*draft);
        }
    }
    res.body="<form action=''><input type=text name=q value=X></form><form><input name=y value=Y></form>";
    read_article(&doc,&res);
    assert(web_form_request(&doc,&res.addr,5,draft,&missing)==FORM_OK&&
           !strcmp(draft,"https://site.test:8443/kategori/index?y=Y"));
    puts("PASS GET draft, controls, encoding, query replacement, blocked forms and limits");
}

static int bytes_seen;
static bool accept_bytes(const u8 *data,u32 n){
    for(u32 i=0;i<n;i++)assert(data[i]==(u8)((bytes_seen+i)%251));
    bytes_seen+=n;
    return true;
}
static bool reject_bytes(const u8 *data,u32 n){
    (void)data;(void)n;return false;
}
static void large_responses(void){
    const int length=HTTP_FILE+773,limit=512*1024*1024;
    const char *fixed="HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: ";
    for(int step=1;step<=72;step+=5){
        Frame f={.bytes=packet,.capacity=65536,.offer_limit=limit};
        Response r={0};
        int size=sprintf(packet,"%s%d\r\n\r\n",fixed,length);
        bytes_seen=0;
        for(int i=0;i<size-1;i++){
            f.used=i+1;
            /* Preserve the next byte across the parser's sentinel. */
            char next=packet[f.used];
            assert(parse_response(&f,&r,false)==RESP_MORE);
            packet[f.used]=next;
        }
        for(int i=0;i<step;i++)packet[size+i]=(char)i;
        f.used=size+step;
        for(int i=0;i<3;i++){
            assert(parse_response(&f,&r,false)==RESP_OFFER);
            assert(!r.body&&r.received==0&&bytes_seen==0&&r.length==length&&r.streamed);
        }
        f.consume=accept_bytes;
        assert(parse_response(&f,&r,false)==RESP_MORE&&bytes_seen==step&&r.received==step);
        while(r.received<length){
            int n=min(f.capacity-f.header,length-r.received);
            for(int i=0;i<n;i++)packet[f.header+i]=(bytes_seen+i)%251;
            f.used+=n;
            ParseResult rc=parse_response(&f,&r,false);
            assert(rc==(bytes_seen==length?RESP_DONE:RESP_MORE));
            assert(r.received==bytes_seen&&f.used==f.header);
        }
        assert(bytes_seen==length&&!r.body);
    }
    const char *bad[]={"8388610\r\nContent-Encoding: gzip","8388610\r\nTransfer-Encoding: chunked",
        "8388610\r\nContent-Range: bytes 0-1/999","536870913","2147483648","999999999999999999",
        "8388610\r\nContent-Length: 8388610"};
    for(int i=0;i<COUNT(bad);i++){
        Frame f={.bytes=packet,.capacity=65536,.offer_limit=limit};
        Response r={0};
        f.used=sprintf(packet,"%s%s\r\n\r\n",fixed,bad[i]);
        assert(parse_response(&f,&r,false)==RESP_INVALID&&!r.streamed);
    }
    for(int test=0;test<3;test++){
        Frame f={.bytes=packet,.capacity=65536,.offer_limit=limit};
        Response r={0};
        f.used=sprintf(packet,"%s%d\r\n\r\nab",fixed,limit);
        assert(parse_response(&f,&r,false)==RESP_OFFER&&r.length==limit);
        f.consume=reject_bytes;
        if(test==2)r.received=r.length-1;
        assert(parse_response(&f,&r,test==1)==RESP_INVALID);
    }
    puts("PASS large fixed-length responses, consent, fragmented payloads, size limits, partial replies and sink abort");
}
int main(void){
    large_responses();
    check_forms();
    EthernetConfig config={0};
    char fields[4][16]={"10.0.2.15","255.255.255.0","10.0.2.2","10.0.2.3"};
    assert(!ipv4_parse(&config,fields));
    char parsed[4][16];ipv4_strings(&config,parsed);
    for(int i=0;i<4;i++)assert(!strcmp(parsed[i],fields[i]));
    const char *bad[]={"0.0.0.0","10.0.2.0","10.0.2.255","10.0.2.256","10.0.2.32.","10.0.2.02","224.0.2.1","127.0.2.1","10.0.2."};
    for(int i=0;i<COUNT(bad);i++){COPY(fields[0],bad[i]);assert(ipv4_parse(&config,fields));}
    COPY(fields[0],"10.0.2.15");
    COPY(fields[1],"255.255.253.0");assert(ipv4_parse(&config,fields));
    COPY(fields[1],"255.255.255.0");COPY(fields[2],"10.0.3.1");assert(ipv4_parse(&config,fields));
    fields[2][0]=fields[3][0]=0;assert(!ipv4_parse(&config,fields));
    puts("IPv4: manual, optional router and DNS, unicast and mask validation: PASS");
    Address a,b;
    assert(parse_url(&a,"Pruva.TEst:8443/folder/file.txt?test=q"));
    assert(!strcmp(a.host,"pruva.test")&&a.port==8443&&a.secure);
    assert(resolve_url(&b,&a,"../belge 1?h=3#ust"));
    assert(!strcmp(b.url,"https://pruva.test:8443/belge%201?h=3"));
    assert(!resolve_url(&b,&a,"file:///a"));
    assert(!resolve_url(&b,&a,"javascript:foo"));
    assert(!parse_url(&b,"http://user@demo.test/"));
    assert(!parse_url(&b,"http://demo.test/\r\nx"));
    assert(!parse_url(&b,"http://-demo.test:8888888"));
    assert(!parse_url(&b,"http://demo..test/"));
    simulate("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5;x=1\r\nMerha\r\n2\r\nba\r\n0\r\nX-Test: 1\r\n\r\n",RESP_DONE);
    assert(!strcmp(res.body,"Merhaba")&&res.length==7);
    simulate("HTTP/1.0 200 OK\r\nContent-Type: text/plain; charset=utf-8\r\n\r\nnote",RESP_DONE);
    assert(!res.html&&res.length==4);
    simulate("HTTP/1.1 200 OK\r\nContent-Length: 6\r\n\r\nhello!",RESP_DONE);
    simulate("HTTP/1.1 200 OK\r\nContent-Length: 6\r\n\r\nhello",RESP_INVALID);
    simulate("HTTP/1.1 200 OK\r\nContent-Length: 6\r\nContent-Length: 5\r\n\r\nhello!",RESP_INVALID);
    simulate("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\nContent-Length: 2\r\n\r\n!!",RESP_INVALID);
    simulate("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nffffffff\r\n\r\n",RESP_INVALID);
    simulate("HTTP/1.1 200 OK\r\nContent-Encoding: gzip\r\n\r\n",RESP_INVALID);
    simulate("HTTP/1.1 301 Moved\r\nLocation: /hello/\r\n\r\n",RESP_DONE);
    assert(!strcmp(res.redirect,"/hello/"));
    simulate("HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nContent-Length: 6\r\n\r\n123456",RESP_DONE);
    assert(res.download&&!strcmp(res.suffix,".png"));
    simulate("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Disposition: attachment; filename=\"data.txt\"\r\n\r\nraw",RESP_DONE);
    assert(res.download&&!strcmp(res.suffix,".txt"));
    simulate("HTTP/1.1 206 OK\r\nContent-Type: image/jpeg\r\n\r\npartial",RESP_INVALID);
    simulate("HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nContent-Type: text/plain\r\n\r\nraw",RESP_INVALID);
    simulate("HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nContent-Length: 8388609\r\n\r\n",RESP_INVALID);
    simulate("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 1048577\r\n\r\n",RESP_INVALID);
    static const char binary[]="HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nTransfer-Encoding: chunked\r\n\r\n2\r\n\0a\r\n2\r\nb\0\r\n0\r\n\r\n";
    for(int step=1;step<95;step++){
        Frame f={.bytes=packet,.capacity=sizeof binary};
        Response r={0};ParseResult code=RESP_MORE;
        while(f.used<(int)sizeof binary-1&&code==RESP_MORE){
            int n=min(step,(int)sizeof binary-1-f.used);
            memcpy(packet+f.used,binary+f.used,n);f.used+=n;
            code=parse_response(&f,&r,false);
        }
        assert(code==RESP_DONE&&r.download&&r.length==4&&!memcmp(r.body,"\0ab\0",4));
    }
    res.body="<title>title</title><h1>Pruva</h1><p>Çay &amp; simit</p><!--hide--><style>div{}</style>"
      "<script>outside();</script><a HREF='../hello/'>Merhaba</a><br> &#x131;";
    res.html=true;res.addr=a;
    read_article(&doc,&res);
    char text[256];
    article_text(&doc,text,sizeof(text));
    assert(!strcmp(text,"Pruva\n\nÇay & simit\n\nMerhaba\nı"));
    assert(doc.nlinks==1&&!strcmp(doc.links[1],"https://pruva.test:8443/hello/"));
    assert(!strcmp(doc.title,"title"));
    res.body="<title>   Kıyı &amp;\n   Işık</title><img src='/p.jpg?a=1&amp;b=2' ALT=' Orman &amp; göl'>"
      "<img src='/p.jpg?a=1&#38;b=2'><img src='//pruva.test/a.png' alt='Farklı port'>"
      "<img src='http://pruva.test:8443/a.png'><img src='https://another.test/a.png'>"
      "<img width=1 src='/tracker'><img data-src='no.png' src='javascript:void(0)'>"
      "<img data:src='no.png' src='data:image/png'><img src='//pruva.test:8443/y.png'>"
      "<a href='/hello/'><img src='/photo.png' alt='Ağaç'></a>"
      "<style><img src='/style'></style><script><img src='/script'></script>";
    read_article(&doc,&res);
    assert(!strcmp(doc.title,"Kıyı & Işık")&&doc.images==3&&doc.count==5);
    assert(doc.words[2].picture==0&&doc.words[4].picture==3&&doc.nlinks==4);
    assert(!strcmp(doc.source[1],"https://pruva.test:8443/p.jpg?a=1&b=2"));
    assert(!strcmp(doc.links[doc.words[4].link],"https://pruva.test:8443/hello/"));
    assert(article_text(&doc,text,sizeof text)>0&&!strcmp(text,"Orman & göl\n\nGörsel\n\nFarklı port\n\nGörsel\n\nAğaç"));
    for(int i=0;i<8000;i++){
        int n=rand()%1024;
        char *buf=malloc(n+1);
        for(int j=0;j<n;j++)buf[j]=(rand()%2)?(rand()%255+1):"<>/=\"?!'> &;\n"[rand()%13];
        buf[n]=0;
        parse_url(&b,buf);
        res.body=buf;read_article(&doc,&res);
        free(buf);
    }
    puts("HTTP framing, fragmented input, links, text, malformed input: PASS");
}
