#ifndef AEGIS64_ACPI_ACPI_H
#define AEGIS64_ACPI_ACPI_H

#include <kernel/types.h>

void acpi_init(uintptr_t multiboot_info);
uintptr_t acpi_get_local_apic_phys(void);
uintptr_t acpi_get_io_apic_phys(void);
int acpi_get_apic_ids(uint8_t *out_ids, int max);

#define MADT_TYPE_LOCAL_APIC           0
#define MADT_TYPE_IO_APIC              1
#define MADT_TYPE_INTERRUPT_OVERRIDE   2
#define MADT_TYPE_NON_MASKABLE_INTERRUPT 4

void acpi_shutdown(void);
void acpi_reboot(void);

#endif
