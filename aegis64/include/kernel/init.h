#ifndef AEGIS64_KERNEL_INIT_H
#define AEGIS64_KERNEL_INIT_H

#include <kernel/types.h>

void kernel_main(uint32_t multiboot_magic, uintptr_t multiboot_info);

#endif
