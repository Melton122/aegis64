#ifndef AEGIS64_KERNEL_PRINTK_H
#define AEGIS64_KERNEL_PRINTK_H

#include <kernel/types.h>

void printk(const char *fmt, ...);
void serial_init(void);
void serial_putc(char ch);
void serial_write(const char *s);

#endif
