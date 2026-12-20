/* No files, sockets or user settings are available inside the importer.
 * The supervisor owns the input buffer, scratch mapping and result pages. */
#include "pruva.h"
#undef view
#include "worker.h"
#include "office.h"
_Static_assert(sizeof(OfficeResult)<=sizeof(PvaSurface),"office reply too large");
void pruva_main(void){
    const OfficeRequest *job=(const OfficeRequest*)(PVA_BASE+PVA_INPUT);
    OfficeResult *reply=(OfficeResult*)(PVA_BASE+PVA_OUTPUT);
    u8 *const memory=(u8*)WORKER_BASE;
    u32 offset=align_up(job->size,4096);
    int rc=OFFICE_INVALID;
    if(job->size&&job->size<=OFFICE_BYTES&&offset<job->capacity&&job->capacity<=WORKER_LIMIT)
        rc=office_open(memory,job->size,job->format,job->index,reply,memory+offset,job->capacity-offset);
    reply->status=rc;
    for(;;)pva_call(WORKER_RETURN,0);
}
