/* The unprivileged codec is synchronously resumed with a bounded message
 * budget. Only this broker sees the node number, revision or file API. */
#include "apps.h"
#include "task.h"
#include "codec.h"
#include "decoder.h"

static Task worker;
static int current,format;
static u32 revision,bytes,budget,percent;
static Wave info;
static CodecPacket *packet;

void decoder_close(void){
    task_stop(&worker);
    current=0;packet=NULL;bytes=percent=0;
    info=(Wave){0};
}
static int exchange(u32 command,u32 frame){
    Node *n=node(current);
    if(!n||!packet||n->type!=NODE_AUDIO||n->len!=bytes||
       file_revision[current]!=revision||fs_child(FS_TRASH,current))return CODEC_ERROR;
    packet->command=command;
    packet->format=format;
    packet->bytes=bytes;
    packet->target=frame;
    packet->count=0;
    u32 interrupts=worker.preemptions;
    for(int j=0;j<32;j++){
        packet->status=CODEC_ERROR;
        if(!task_worker_step(&worker)||worker.preemptions-interrupts>100)return CODEC_ERROR;
        if(packet->status==CODEC_OK)return CODEC_OK;
        if(packet->status==CODEC_MORE){
            if(command==CODEC_READ||format!=CODEC_MP3||!budget||
               packet->progress<percent||packet->progress>99)return CODEC_ERROR;
            budget--;percent=packet->progress;
            return CODEC_MORE;
        }
        if(packet->status!=CODEC_NEED)return CODEC_ERROR;
        u32 offset=packet->offset;
        if(offset>=bytes||(offset&(CODEC_BLOCK-1)))return CODEC_ERROR;
        u32 size=min(CODEC_BLOCK,bytes-offset);
        if(!fs_read_at(current,offset,packet->input,size))return CODEC_ERROR;
        packet->received=size;
    }
    return CODEC_ERROR;
}
static int prepare(u32 command,Wave *stream){
    int status=exchange(command,0);
    if(status==CODEC_MORE)return DECODE_INDEX;
    if(status!=CODEC_OK||!packet->frames||packet->frames>0x7fffffffu||
       packet->rate<8000||packet->rate>96000||!packet->channels||packet->channels>2){
        decoder_close();return DECODE_ERROR;
    }
    percent=100;
    info=(Wave){.frames=packet->frames,.hz=packet->rate,.channels=packet->channels,.depth=16};
    *stream=info;
    logf_("Codec: %s ready frames=%u rate=%u channels=%u\n",
        format==CODEC_MP3?"MP3":"FLAC",info.frames,info.hz,info.channels);
    return DECODE_READY;
}
int decoder_open(int file,int type,Wave *stream){
    decoder_close();
    Node *n=node(file);
    if(!n||n->type!=NODE_AUDIO||!n->len||n->len>(512u<<20))return DECODE_ERROR;
    if(type!=MEDIA_MP3&&type!=MEDIA_FLAC)return DECODE_ERROR;
    size_t size;
    const void *program=application_package(A_CODEC,&size);
    if(!task_worker_start(&worker,program,size)){decoder_close();return DECODE_ERROR;}
    current=file;revision=file_revision[file];bytes=n->len;budget=bytes/(2*CODEC_BLOCK)+1;
    format=type==MEDIA_MP3?CODEC_MP3:CODEC_FLAC;
    packet=(CodecPacket*)(worker.space+PVA_OUTPUT);
    return prepare(CODEC_OPEN,stream);
}
int decoder_scan(Wave *stream){return prepare(CODEC_SCAN,stream);}
int decoder_progress(void){return percent;}
const u8 *decoder_window(u32 first,Wave *slice){
    if(first>=info.frames||exchange(CODEC_READ,first)!=CODEC_OK||
       packet->frames!=info.frames||packet->rate!=info.hz||packet->channels!=info.channels||
       packet->count!=(u32)min(CODEC_SAMPLES,info.frames-first)){
        decoder_close();return NULL;
    }
    *slice=info;slice->frames=packet->count;
    return (const u8*)packet->samples;
}
