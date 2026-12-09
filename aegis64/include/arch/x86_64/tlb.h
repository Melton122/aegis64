#ifndef AEGIS64_ARCH_TLB_H
#define AEGIS64_ARCH_TLB_H

#include <kernel/types.h>

/* TLB shootdown via IPI to all CPUs */
void tlb_flush_remote(uint64_t addr);
void tlb_flush_remote_all(void);

#endif
