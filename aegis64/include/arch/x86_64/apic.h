#ifndef AEGIS64_ARCH_APIC_H
#define AEGIS64_ARCH_APIC_H

#include <kernel/types.h>

void apic_init(void);
void apic_timer_init(uint32_t hz);
void apic_eoi(void);
void apic_send_ipi(uint8_t lapic_id, uint32_t val);
uint8_t apic_get_id(void);

#endif
