#ifndef AEGIS64_ARCH_X86_64_TSS_H
#define AEGIS64_ARCH_X86_64_TSS_H

#include <kernel/types.h>

struct tss_entry {
    uint32_t reserved0;
    uint64_t rsp[3];
    uint64_t reserved1;
    uint64_t ist[7];
    uint64_t reserved2;
    uint16_t reserved3;
    uint16_t iomap_base;
} __attribute__((packed));

void tss_init(void);
void tss_set_rsp0(uintptr_t rsp0);
struct tss_entry *tss_get_bsp(void);

#endif
