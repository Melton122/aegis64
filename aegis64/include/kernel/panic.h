#ifndef AEGIS64_KERNEL_PANIC_H
#define AEGIS64_KERNEL_PANIC_H

#include <kernel/types.h>

__attribute__((noreturn)) void panic(const char *fmt, ...);
void print_hex64(uint64_t value);

#endif
