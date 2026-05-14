#ifndef AEGIS64_KERNEL_PANIC_H
#define AEGIS64_KERNEL_PANIC_H

__attribute__((noreturn)) void panic(const char *fmt, ...);

#endif
