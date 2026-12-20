#pragma once
#include "office.h"
#include "task.h"
enum {JOB_IDLE,JOB_LOADING,JOB_PARSING,JOB_READY,JOB_CHOOSE,JOB_FAILED};
typedef struct {
    Task task;
    u8 *memory;
    const OfficeResult *result;
    OfficeRequest request;
    int source,phase,error,focus,top,visible;
    u32 revision,loaded;
} OfficeJob;
enum {OWN_WORD=0x5744,OWN_SHEET=0x584c};
void office_start(OfficeJob *job,int source,int index);
void office_close(OfficeJob *job);
void office_poll(OfficeJob *job);
const char *office_error(int code);
const char *office_warning(int flags);
int office_kind(int id);
