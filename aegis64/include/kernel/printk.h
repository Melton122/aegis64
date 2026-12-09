#ifndef AEGIS64_KERNEL_PRINTK_H
#define AEGIS64_KERNEL_PRINTK_H

#include <kernel/types.h>

void printk(const char *fmt, ...);
void serial_init(void);
void serial_putc(char ch);
void serial_write(const char *s);

/* Logging levels */
#define LOG_OK(msg)     printk("[  OK  ] " msg "\n")
#define LOG_OK_F(fmt, ...) printk("[  OK  ] " fmt "\n", ##__VA_ARGS__)
#define LOG_WARN(msg)   printk("[ WARN ] " msg "\n")
#define LOG_WARN_F(fmt, ...) printk("[ WARN ] " fmt "\n", ##__VA_ARGS__)
#define LOG_FAIL(msg)   printk("[ FAIL ] " msg "\n")
#define LOG_FAIL_F(fmt, ...) printk("[ FAIL ] " fmt "\n", ##__VA_ARGS__)
#define LOG_INFO(msg)   printk("[ INFO ] " msg "\n")
#define LOG_INFO_F(fmt, ...) printk("[ INFO ] " fmt "\n", ##__VA_ARGS__)

#endif
