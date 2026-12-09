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

static void print_uint(uint64_t n, int base, int uppercase, int width, char pad)
{
    char buf[64];
    int i = 0;
    const char *digits = uppercase ? "0123456789ABCDEF" : "0123456789abcdef";

    if (n == 0) {
        buf[i++] = '0';
    } else {
        while (n > 0) {
            buf[i++] = digits[n % base];
            n /= base;
        }
    }

    /* Pad with specified character */
    while (i < width) {
        buf[i++] = pad;
    }

    /* Output in reverse */
    while (i > 0) {
        putchar(buf[--i]);
    }
}

static void print_int(int64_t n, int base, int width, char pad)
{
    if (n < 0) {
        putchar('-');
        n = -n;
    }
    print_uint(n, base, 0, width, pad);
}

int printf(const char *format, ...)
{
    va_list args;
    va_start(args, format);

    while (*format) {
        if (*format == '%') {
            format++;

            /* Parse width and padding */
            int width = 0;
            char pad = ' ';
            if (*format == '0') {
                pad = '0';
                format++;
            }
            while (*format >= '0' && *format <= '9') {
                width = width * 10 + (*format - '0');
                format++;
            }

            /* Parse length modifier */
            int long_long = 0;
            if (*format == 'l') {
                format++;
                if (*format == 'l') {
                    long_long = 1;
                    format++;
                }
            }

            switch (*format) {
            case 'd':
            case 'i':
                if (long_long)
                    print_int(va_arg(args, long long), 10, width, pad);
                else
                    print_int(va_arg(args, int), 10, width, pad);
                break;
            case 'u':
                if (long_long)
                    print_uint(va_arg(args, unsigned long long), 10, 0, width, pad);
                else
                    print_uint(va_arg(args, unsigned int), 10, 0, width, pad);
                break;
            case 'x':
                if (long_long)
                    print_uint(va_arg(args, unsigned long long), 16, 0, width, pad);
                else
                    print_uint(va_arg(args, unsigned int), 16, 0, width, pad);
                break;
            case 'X':
                if (long_long)
                    print_uint(va_arg(args, unsigned long long), 16, 1, width, pad);
                else
                    print_uint(va_arg(args, unsigned int), 16, 1, width, pad);
                break;
            case 'p': {
                uint64_t v = (uint64_t)va_arg(args, void *);
                putchar('0'); putchar('x');
                print_uint(v, 16, 0, 16, '0');
                break;
            }
            case 's': {
                const char *s = va_arg(args, const char *);
                if (!s) s = "(null)";
                int len = strlen(s);
                while (len < width) { putchar(' '); len++; }
                while (*s) putchar(*s++);
                break;
            }
            case 'c':
                putchar((char)va_arg(args, int));
                break;
            case '%':
                putchar('%');
                break;
            default:
                putchar('%');
                putchar(*format);
                break;
            }
        } else {
            putchar(*format);
        }
        format++;
    }

    va_end(args);
    return 0;
}

int snprintf(char *buf, size_t size, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    size_t pos = 0;

    while (*format && pos < size - 1) {
        if (*format == '%') {
            format++;
            int width = 0;
            char pad = ' ';
            if (*format == '0') { pad = '0'; format++; }
            while (*format >= '0' && *format <= '9') {
                width = width * 10 + (*format - '0');
                format++;
            }
            int long_long = 0;
            if (*format == 'l') { format++; if (*format == 'l') { long_long = 1; format++; } }

            char tmp[64];
            int tlen = 0;

            switch (*format) {
            case 'd': case 'i': {
                long long v = long_long ? va_arg(args, long long) : va_arg(args, int);
                if (v < 0) { tmp[tlen++] = '-'; v = -v; }
                char *p = tmp + tlen;
                unsigned long long uv = (unsigned long long)v;
                if (uv == 0) { *p++ = '0'; }
                else { while (uv > 0) { *p++ = '0' + uv % 10; uv /= 10; } }
                tlen = (int)(p - tmp);
                /* reverse digits after potential sign */
                for (int i = (tmp[0] == '-') ? 1 : 0; i < tlen / 2; i++) {
                    char c = tmp[i]; tmp[i] = tmp[tlen - 1 - i]; tmp[tlen - 1 - i] = c;
                }
                break;
            }
            case 'u': {
                unsigned long long v = long_long ? va_arg(args, unsigned long long) : va_arg(args, unsigned int);
                char *p = tmp;
                if (v == 0) { *p++ = '0'; }
                else { while (v > 0) { *p++ = '0' + v % 10; v /= 10; } }
                tlen = (int)(p - tmp);
                for (int i = 0; i < tlen / 2; i++) {
                    char c = tmp[i]; tmp[i] = tmp[tlen - 1 - i]; tmp[tlen - 1 - i] = c;
                }
                break;
            }
            case 'x': case 'X': {
                unsigned long long v = long_long ? va_arg(args, unsigned long long) : va_arg(args, unsigned int);
                const char *dig = (*format == 'X') ? "0123456789ABCDEF" : "0123456789abcdef";
                char *p = tmp;
                if (v == 0) { *p++ = '0'; }
                else { while (v > 0) { *p++ = dig[v % 16]; v /= 16; } }
                tlen = (int)(p - tmp);
                while (tlen < width) { buf[pos++] = pad; if (pos >= size) goto done; tlen++; }
                for (int i = 0; i < tlen / 2; i++) {
                    char c = tmp[i]; tmp[i] = tmp[tlen - 1 - i]; tmp[tlen - 1 - i] = c;
                }
                break;
            }
            case 's': {
                const char *s = va_arg(args, const char *);
                if (!s) s = "(null)";
                tlen = strlen(s);
                memcpy(tmp, s, tlen);
                break;
            }
            case 'c':
                tmp[tlen++] = (char)va_arg(args, int);
                break;
            default:
                tmp[tlen++] = '%';
                tmp[tlen++] = *format;
                break;
            }

            for (int i = 0; i < tlen && pos < size - 1; i++)
                buf[pos++] = tmp[i];
        } else {
            buf[pos++] = *format;
        }
        format++;
    }
done:
    buf[pos] = '\0';
    va_end(args);
    return (int)pos;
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
