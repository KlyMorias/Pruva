#pragma once
#include "base.h"

/* Only checksum-verified ACPI tables are referenced after boot. The
 * firmware's own pages remain reserved outside of the kernel arena. */
typedef struct {
    u16 pm1a,pm1b,s5a,s5b,reset_port,pm_timer;
    u32 smi;
    u8 enable,reset_value;
    bool legacy_pic;
    u64 hpet;
    u32 count,id[64];
} Acpi;
extern Acpi acpi;
void firmware_init(void);
bool acpi_topology(Acpi *out,const u8 *table,u32 length);
bool acpi_power(Acpi *out,const u8 *table,u32 length);
void clock_init(void);
void timer_init(void);
void local_eoi(void) __attribute__((target("general-regs-only")));
#define LAPIC_TIMER_VECTOR 64
#define LAPIC_SPURIOUS_VECTOR 255

#define LAPIC_WORK_VECTOR 65
bool apic_running(void);
u32 apic_read_id(void);
bool apic_send(u32 id,u32 command);
void apic_worker_init(void);
void *processor_stack(void);
void processor_descriptors(int index);
void protect_startup_page(u64 a,bool executable);
enum { PROCESSOR_LIMIT=8 };
