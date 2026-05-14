#ifndef AEGIS64_ARCH_X86_64_IOAPIC_H
#define AEGIS64_ARCH_X86_64_IOAPIC_H

#include <kernel/types.h>

void ioapic_init(void);
void ioapic_set_redirection(uint32_t gsi, uint8_t vector, uint8_t apic_id);

#endif
