#include <arch/x86_64/io.h>
#include <kernel/printk.h>
#include <kernel/spinlock.h>
#include <kernel/types.h>

#include <stdarg.h>

#define COM1 0x3F8
#define LOG_BUFFER_SIZE (64 * 1024)

static char log_buffer[LOG_BUFFER_SIZE];
static uint32_t log_head = 0;
static uint32_t log_tail = 0;

static void log_putc(char ch)
{
    log_buffer[log_head % LOG_BUFFER_SIZE] = ch;
    log_head++;
    if (log_head - log_tail > LOG_BUFFER_SIZE) {
        log_tail = log_head - LOG_BUFFER_SIZE;
    }
}

void serial_init(void)
{
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x80);
    outb(COM1 + 0, 0x03);
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x03);
    outb(COM1 + 2, 0xC7);
    outb(COM1 + 4, 0x0B);
}

static int serial_ready(void)
{
    return inb(COM1 + 5) & 0x20;
}

int serial_has_data(void)
{
    return inb(COM1 + 5) & 0x01;
}

char serial_getc(void)
{
    if (serial_has_data()) {
        return inb(COM1 + 0);
    }
    return 0;
}

void serial_putc(char ch)
{
    if (ch == '\n')
        serial_putc('\r');
    while (!serial_ready())
        ;
    outb(COM1, (uint8_t)ch);
}

void serial_write(const char *s)
{
    while (*s)
        serial_putc(*s++);
}

static void print_uint(uint64_t value, unsigned base)
{
    char buf[32];
    const char *digits = "0123456789abcdef";
    size_t i = 0;

    if (value == 0) {
        serial_putc('0');
        return;
    }

    while (value) {
        buf[i++] = digits[value % base];
        value /= base;
    }

    while (i)
        serial_putc(buf[--i]);
}

static void vprintk(const char *fmt, va_list ap)
{
    for (; *fmt; fmt++) {
        if (*fmt != '%') {
            serial_putc(*fmt);
            log_putc(*fmt);
            continue;
        }

        fmt++;
        switch (*fmt) {
        case '%':
            serial_putc('%');
            break;
        case 's': {
            const char *s = va_arg(ap, const char *);
            serial_write(s ? s : "(null)");
            break;
        }
        case 'c':
            serial_putc((char)va_arg(ap, int));
            break;
        case 'd':
        case 'i': {
            int val = va_arg(ap, int);
            if (val < 0) {
                serial_putc('-');
                print_uint((uint32_t)-val, 10);
            } else {
                print_uint((uint32_t)val, 10);
            }
            break;
        }
        case 'u':
            print_uint(va_arg(ap, unsigned), 10);
            break;
        case 'x':
            print_uint(va_arg(ap, unsigned), 16);
            break;
        case 'p':
            serial_write("0x");
            print_uint((uintptr_t)va_arg(ap, void *), 16);
            break;
        case 'l':
            if (fmt[1] == 'x') {
                fmt++;
                print_uint(va_arg(ap, unsigned long), 16);
            } else if (fmt[1] == 'u') {
                fmt++;
                print_uint(va_arg(ap, unsigned long), 10);
            }
            break;
        default:
            serial_putc('%');
            serial_putc(*fmt);
            break;
        }
    }
}

static spinlock_t printk_lock = SPINLOCK_INIT;

void printk(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    
    uint64_t rflags;
    __asm__ volatile (
        "pushfq\n"
        "pop %0\n"
        "cli"
        : "=rm"(rflags)
        :
        : "memory"
    );

    spinlock_acquire(&printk_lock);
    vprintk(fmt, ap);
    spinlock_release(&printk_lock);

    __asm__ volatile (
        "push %0\n"
        "popfq"
        :
        : "rm"(rflags)
        : "memory", "cc"
    );

    va_end(ap);
}

size_t get_kernel_log(char *buf, size_t size)
{
    uint64_t rflags;
    __asm__ volatile (
        "pushfq\n"
        "pop %0\n"
        "cli"
        : "=rm"(rflags)
        :
        : "memory"
    );

    spinlock_acquire(&printk_lock);
    size_t available = log_head - log_tail;
    size_t to_copy = (available > size) ? size : available;
    
    for (size_t i = 0; i < to_copy; i++) {
        buf[i] = log_buffer[(log_tail + i) % LOG_BUFFER_SIZE];
    }
    
    spinlock_release(&printk_lock);

    __asm__ volatile (
        "push %0\n"
        "popfq"
        :
        : "rm"(rflags)
        : "memory", "cc"
    );

    return to_copy;
}
