#pragma once
#include "base.h"

enum { URL_SIZE=768, HOST_SIZE=128, HEADER_LIMIT=16*1024, HTTP_DOCUMENT=1024*1024, HTTP_FILE=8*1024*1024, REPLY_LIMIT=HTTP_FILE+65536 };
typedef struct {
    bool secure;
    int port;
    char host[HOST_SIZE],authority[HOST_SIZE+8],path[URL_SIZE],url[URL_SIZE];
} Address;
bool parse_url(Address *out,const char *input);
bool resolve_url(Address *out,const Address *base,const char *link);

typedef enum { HTTP_IDLE,HTTP_RESOLVING,HTTP_CONNECTING,HTTP_TLS,HTTP_WAITING,HTTP_READY,HTTP_ERROR } Phase;
typedef struct {
    Phase phase;
    Address addr;
    bool html,gzip,download;
    char suffix[6];
    int status,length;
    const char *error;
    char *body;
    char redirect[URL_SIZE];
} Response;
extern Response response;
bool http_begin(const Address *addr);
void http_cancel(void);
void http_pump(void);
void *http_take_file(void);
static inline bool http_loading(void){return response.phase>HTTP_IDLE&&response.phase<HTTP_READY;}
/* Parsing is isolated from TCP so framing can be tested without a NIC. */
typedef struct {
    char *bytes;
    int used,header,content_len,scan,decoded,capacity;
    bool chunked;
} Frame;
typedef enum {RESP_INVALID=-1,RESP_MORE,RESP_DONE} ParseResult;
ParseResult parse_response(Frame *frame,Response *resp,bool final);
