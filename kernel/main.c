#include "network.h"
#include "sound.h"
#include "fs.h"
#include "storage.h"
#include "io.h"
#include "format.h"
#include "platform.h"
#include "ui.h"
BootInfo *boot;
const Payload *payload;
const char *const labels[]={"BIOS","UEFI"};
void guard_init(void);
__attribute__((no_stack_protector)) void kmain(BootInfo *bi){
    guard_init();
    boot=bi;
    serial_init();
    logf_("PRUVA kernel / %s / %ux%u / fb=%lx / base=%lx / %lu MiB\n",labels[bi->efi],bi->width,bi->height,bi->framebuffer,bi->arena,bi->memory_bytes>>20);
    payload=(const Payload*)(bi->arena+PAYLOAD_OFF);
    if(bi->magic!=PRUVA_MAGIC||!payload_ok(payload))panic("CRC");
    logf_("PRUVA payload verified.\n");
    if(boot->recovery)logf_("System: recovered from PRUVA.BAK\n");
    platform_init();
    gfx_init((const u8*)payload+payload->assets,payload->abytes);
    splash(0);splash(16);
    pci_scan();sound_init();input_init();splash(42);storage_init();splash(66);
    for(int i=0;i<drive_count;i++)logf_("Disk %d blank header=%d\n",i,disk_probe_blank(drives+i));
    fs_init();network_init();splash(82);ui_init();splash(100);
    ui_frame();present_cursor(true,ui_cursor_visible());
    logf_("PRUVA graphics ready.\n");
    for(;;){
        input_poll();sound_tick();network_poll();fs_auto();ui_tick();Event e;bool moved=false;
        while(event_read(&e)){if(e.type==EV_MOVE)moved=true;ui_event(e);}
        if(!dirty&&ui_partial())moved=true;
        if(dirty){ui_frame();present_cursor(true,ui_cursor_visible());}
        else if(moved)present_cursor(false,ui_cursor_visible());
        cpu_idle();
    }
}
