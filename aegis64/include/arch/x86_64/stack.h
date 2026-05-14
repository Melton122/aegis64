#ifndef AEGIS64_ARCH_X86_64_STACK_H
#define AEGIS64_ARCH_X86_64_STACK_H

#include <kernel/types.h>

typedef void (*kernel_entry_fn)(uint32_t multiboot_magic, uintptr_t multiboot_info);

__attribute__((noreturn))
void kernel_stack_enter(kernel_entry_fn entry,
                        uint32_t multiboot_magic,
                        uintptr_t multiboot_info,
                        void *stack_top);

#endif
