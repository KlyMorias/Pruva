/* Test-only programs, linked with the normal SDK, never included in
 * release media. The caller checks that the desktop survives both cases. */
#include "pruva.h"
void pruva_main(void){
    uint64_t stop=pruva->ms;
    (void)stop;
    if(pruva->store_capacity!=PVA_STORE_SIZE||pruva->saved_bytes||pruva_record[0])quit();
#ifdef TEST_FAULT
    uint8_t tag=97;
#else
    uint8_t tag=42;
#endif
    pruva_record[0]=tag;pruva_record[PVA_STORE_SIZE-1]=tag+1;
    if(pva_call(PVA_SAVE,((uint64_t)1<<32)+16)!=PVA_SAVE_FAILED||
       pva_call(PVA_SAVE,PVA_STORE_SIZE+1)!=PVA_SAVE_FAILED||
       save_record(PVA_STORE_SIZE)!=PVA_SAVE_MEMORY||
       save_record(3)!=PVA_SAVE_BUSY)quit();
    pruva_record[0]=0;pruva_record[PVA_STORE_SIZE-1]=0;
    if(restore_record()!=PVA_STORE_SIZE||pruva_record[0]!=tag||
       pruva_record[PVA_STORE_SIZE-1]!=tag+1)quit();
    volatile uint64_t product=1;
    for(unsigned i=0;i<14000000;i++)product=product*6364136223846793005ull+1;
    view->pixels[40][40]=(uint32_t)product;
    present_frame(20);
#ifdef TEST_FAULT
    __asm__ volatile("ud2");
#endif
    quit();
}
