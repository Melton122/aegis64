#ifndef USER_LIBC_STDIO_H
#define USER_LIBC_STDIO_H

#include <stddef.h>

int putchar(int c);
int puts(const char *s);
int getchar(void);
int printf(const char *format, ...);
int snprintf(char *buf, size_t size, const char *format, ...);
int fflush(void *stream);

#define stdout ((void *)1)

#endif
