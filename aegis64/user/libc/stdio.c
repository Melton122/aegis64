#include "stdio.h"
#include "string.h"
#include "syscall.h"
#include <stdarg.h>

int putchar(int c)
{
    char ch = c;
    syscall3(SYS_WRITE, 1, (uint64_t)&ch, 1);
    return c;
}

int puts(const char *s)
{
    syscall3(SYS_WRITE, 1, (uint64_t)s, strlen(s));
    putchar('\n');
    return 0;
}

int getchar(void)
{
    char c;
    int64_t ret = syscall3(SYS_READ, 0, (uint64_t)&c, 1);
    if (ret == 1) return c;
    return -1;
}

static void print_uint(uint64_t n, int base)
{
    char buf[64];
    int i = 0;
    if (n == 0) {
        putchar('0');
        return;
    }
    while (n > 0) {
        int rem = n % base;
        buf[i++] = (rem < 10) ? (rem + '0') : (rem - 10 + 'a');
        n /= base;
    }
    while (i > 0) {
        putchar(buf[--i]);
    }
}

static void print_int(int64_t n, int base)
{
    if (n < 0) {
        putchar('-');
        n = -n;
    }
    print_uint(n, base);
}

int printf(const char *format, ...)
{
    va_list args;
    va_start(args, format);

    while (*format) {
        if (*format == '%') {
            format++;
            switch (*format) {
            case 'd':
                print_int(va_arg(args, int), 10);
                break;
            case 'u':
                print_uint(va_arg(args, unsigned int), 10);
                break;
            case 'x':
                print_uint(va_arg(args, unsigned int), 16);
                break;
            case 'p':
                putchar('0'); putchar('x');
                print_uint((uint64_t)va_arg(args, void *), 16);
                break;
            case 's': {
                const char *s = va_arg(args, const char *);
                if (!s) s = "(null)";
                while (*s) putchar(*s++);
                break;
            }
            case 'c':
                putchar((char)va_arg(args, int));
                break;
            case '%':
                putchar('%');
                break;
            }
        } else {
            putchar(*format);
        }
        format++;
    }

    va_end(args);
    return 0; /* Returning 0 for simplicity */
}

int fseek(void *stream, long offset, int whence)
{
    (void)stream;
    (void)offset;
    (void)whence;
    return 0;
}

long ftell(void *stream)
{
    (void)stream;
    return 0;
}
void rewind(void *stream) { fseek(stream, 0, 0); }
int fflush(void *stream) { (void)stream; return 0; }
