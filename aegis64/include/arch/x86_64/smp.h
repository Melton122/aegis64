#ifndef AEGIS64_ARCH_SMP_H
#define AEGIS64_ARCH_SMP_H

#include <kernel/types.h>

void smp_init(void);

/* Secondary core entry point (called from trampoline) */
void ap_main(void);

#endif
