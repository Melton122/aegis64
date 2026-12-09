#include <arch/x86_64/io.h>
#include <kernel/printk.h>
#include <kernel/spinlock.h>
#include <kernel/types.h>
#include <lib/string.h>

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
    if (log_head - log_tail > LOG_BUFFER_SIZE)
        log_tail = log_head - LOG_BUFFER_SIZE;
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
    if (serial_has_data())
        return inb(COM1 + 0);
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

static void emit(char ch)
{
    serial_putc(ch);
    log_putc(ch);
}

static void emit_str(const char *s)
{
    while (*s) emit(*s++);
}

static void print_uint_fmt(uint64_t value, unsigned base, int uppercase,
                           int width, char pad)
{
    char buf[64];
    const char *digits = uppercase ? "0123456789ABCDEF" : "0123456789abcdef";
    int i = 0;

    if (value == 0) {
        buf[i++] = '0';
    } else {
        while (value) {
            buf[i++] = digits[value % base];
            value /= base;
        }
    }

    while (i < width)
        buf[i++] = pad;

    while (i)
        emit(buf[--i]);
}

static void print_int_fmt(int64_t value, int width, char pad)
{
    if (value < 0) {
        emit('-');
        value = -value;
    }
    print_uint_fmt((uint64_t)value, 10, 0, width, pad);
}

static void vprintk(const char *fmt, va_list ap)
{
    for (; *fmt; fmt++) {
        if (*fmt != '%') {
            emit(*fmt);
            continue;
        }

        fmt++;

        /* Parse width and padding */
        int width = 0;
        char pad = ' ';
        if (*fmt == '0') {
            pad = '0';
            fmt++;
        }
        while (*fmt >= '0' && *fmt <= '9') {
            width = width * 10 + (*fmt - '0');
            fmt++;
        }

        /* Parse length modifier */
        int long_long = 0;
        if (*fmt == 'l') {
            fmt++;
            if (*fmt == 'l') {
                long_long = 1;
                fmt++;
            }
        }

        switch (*fmt) {
        case '%':
            emit('%');
            break;
        case 's': {
            const char *s = va_arg(ap, const char *);
            emit_str(s ? s : "(null)");
            break;
        }
        case 'c':
            emit((char)va_arg(ap, int));
            break;
        case 'd':
        case 'i':
            if (long_long)
                print_int_fmt(va_arg(ap, long long), width, pad);
            else
                print_int_fmt(va_arg(ap, int), width, pad);
            break;
        case 'u':
            if (long_long)
                print_uint_fmt(va_arg(ap, unsigned long long), 10, 0, width, pad);
            else
                print_uint_fmt(va_arg(ap, unsigned), 10, 0, width, pad);
            break;
        case 'x':
            if (long_long)
                print_uint_fmt(va_arg(ap, unsigned long long), 16, 0, width, pad);
            else
                print_uint_fmt(va_arg(ap, unsigned), 16, 0, width, pad);
            break;
        case 'X':
            if (long_long)
                print_uint_fmt(va_arg(ap, unsigned long long), 16, 1, width, pad);
            else
                print_uint_fmt(va_arg(ap, unsigned), 16, 1, width, pad);
            break;
        case 'p': {
            uint64_t v = (uint64_t)va_arg(ap, void *);
            emit('0'); emit('x');
            print_uint_fmt(v, 16, 0, 16, '0');
            break;
        }
        default:
            emit('%');
            emit(*fmt);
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
    __asm__ volatile("pushfq\npop %0\ncli" : "=rm"(rflags) :: "memory");

    spinlock_acquire(&printk_lock);
    vprintk(fmt, ap);
    spinlock_release(&printk_lock);

    __asm__ volatile("push %0\npopfq" :: "rm"(rflags) : "memory", "cc");
    va_end(ap);
}

size_t get_kernel_log(char *buf, size_t size)
{
    uint64_t rflags;
    __asm__ volatile("pushfq\npop %0\ncli" : "=rm"(rflags) :: "memory");

    spinlock_acquire(&printk_lock);
    size_t available = log_head - log_tail;
    size_t to_copy = (available > size) ? size : available;
    for (size_t i = 0; i < to_copy; i++)
        buf[i] = log_buffer[(log_tail + i) % LOG_BUFFER_SIZE];
    spinlock_release(&printk_lock);

    __asm__ volatile("push %0\npopfq" :: "rm"(rflags) : "memory", "cc");
    return to_copy;
}
