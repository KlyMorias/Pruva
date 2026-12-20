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

typedef enum { HTTP_IDLE,HTTP_RESOLVING,HTTP_CONNECTING,HTTP_TLS,HTTP_WAITING,HTTP_OFFER,HTTP_READY,HTTP_ERROR } Phase;
typedef struct {
    Phase phase;
    Address addr;
    bool html,gzip,download,streamed,paused;
    char suffix[6];
    int status,length,received;
    const char *error;
    char *body;
    char redirect[URL_SIZE];
} Response;
/* One request owns its TCP callbacks, receive ring, decoder and TLS state.
 * Only a top-level navigation may set offer_limit. No stream consumer runs
 * until a separate explicit accept on the same connection. */
typedef struct Http Http;
typedef bool (*HttpConsume)(const u8 *bytes,u32 count);
Http *http_begin(const Address *addr,u32 offer_limit);
const Response *http_poll(Http *h);
void *http_take_file(Http *h);
bool http_accept(Http *h,HttpConsume consume);
bool http_pause(Http *h,bool paused);
void http_cancel(Http **owner);
void http_disconnect(void);
/* Parsing is isolated from TCP so framing can be tested without a NIC. */
typedef struct {
    char *bytes;
    int used,header,content_len,scan,decoded,capacity;
    bool chunked;
    u32 offer_limit;
    HttpConsume consume;
} Frame;
typedef enum {RESP_INVALID=-1,RESP_MORE,RESP_DONE,RESP_OFFER} ParseResult;
ParseResult parse_response(Frame *frame,Response *resp,bool final);
