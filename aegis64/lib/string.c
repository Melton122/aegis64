#include <kernel/types.h>

void *memset(void *dst, int value, size_t n)
{
    uint8_t *p = dst;
    while (n--)
        *p++ = (uint8_t)value;
    return dst;
}

void *memcpy(void *dst, const void *src, size_t n)
{
    uint8_t *d = dst;
    const uint8_t *s = src;
    while (n--)
        *d++ = *s++;
    return dst;
}

void *memmove(void *dst, const void *src, size_t n)
{
    uint8_t *d = dst;
    const uint8_t *s = src;

    if (d == s || n == 0)
        return dst;

    if (d < s) {
        while (n--)
            *d++ = *s++;
    } else {
        d += n;
        s += n;
        while (n--)
            *--d = *--s;
    }

    return dst;
}

int memcmp(const void *a, const void *b, size_t n)
{
    const uint8_t *pa = a;
    const uint8_t *pb = b;

    while (n--) {
        if (*pa != *pb)
            return (int)*pa - (int)*pb;
        pa++;
        pb++;
    }

    return 0;
}

size_t strlen(const char *s)
{
    size_t n = 0;
    while (s[n])
        n++;
    return n;
}

char *strcpy(char *dst, const char *src)
{
    char *p = dst;
    while ((*p++ = *src++))
        ;
    return dst;
}

char *strncpy(char *dst, const char *src, size_t n)
{
    char *p = dst;
    while (n > 0 && (*p++ = *src++))
        n--;
    while (n > 0) {
        *p++ = '\0';
        n--;
    }
    return dst;
}

int strcmp(const char *s1, const char *s2)
{
    while (*s1 && (*s1 == *s2)) {
        s1++;
        s2++;
    }
    return *(unsigned char *)s1 - *(unsigned char *)s2;
}

int ksprintf(char *buf, const char *fmt, ...)
{
    char *p = buf;
    __builtin_va_list args;
    __builtin_va_start(args, fmt);

    while (*fmt) {
        if (*fmt == '%') {
            fmt++;
            if (*fmt == 's') {
                char *s = __builtin_va_arg(args, char *);
                while (*s) *p++ = *s++;
            } else if (*fmt == 'd') {
                int n = __builtin_va_arg(args, int);
                if (n == 0) { *p++ = '0'; }
                else {
                    if (n < 0) { *p++ = '-'; n = -n; }
                    char tmp[10]; int i = 0;
                    while (n) { tmp[i++] = (n % 10) + '0'; n /= 10; }
                    while (i--) *p++ = tmp[i];
                }
            } else if (*fmt == 'x' || *fmt == 'p') {
                uint64_t n;
                if (*fmt == 'x') n = __builtin_va_arg(args, uint32_t);
                else n = __builtin_va_arg(args, uint64_t);
                
                if (n == 0) { *p++ = '0'; }
                else {
                    char tmp[16]; int i = 0;
                    const char *hex = "0123456789abcdef";
                    while (n) { tmp[i++] = hex[n & 0xF]; n >>= 4; }
                    while (i--) *p++ = tmp[i];
                }
            }
        } else {
            *p++ = *fmt;
        }
        fmt++;
    }
    *p = '\0';
    __builtin_va_end(args);
    return p - buf;
}
