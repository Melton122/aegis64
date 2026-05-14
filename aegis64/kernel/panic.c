#include <kernel/panic.h>
#include <kernel/printk.h>

#include <stdarg.h>

__attribute__((noreturn)) void panic(const char *fmt, ...)
{
    va_list ap;

    serial_write("\nPANIC: ");
    va_start(ap, fmt);
    for (const char *p = fmt; *p; p++) {
        if (*p == '%' && p[1] == 's') {
            p++;
            serial_write(va_arg(ap, const char *));
        } else {
            serial_putc(*p);
        }
    }
    va_end(ap);
    serial_write("\n");

    for (;;) {
        __asm__ volatile ("cli; hlt");
    }
}
