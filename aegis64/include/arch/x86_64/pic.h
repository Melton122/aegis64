#ifndef AEGIS64_ARCH_X86_64_PIC_H
#define AEGIS64_ARCH_X86_64_PIC_H

#include <kernel/types.h>

#define PIC_IRQ_BASE 32

void pic_remap(uint8_t master_base, uint8_t slave_base);
void pic_mask_all(void);
void pic_unmask_irq(uint8_t irq);
void pic_send_eoi(uint8_t irq);

#endif
