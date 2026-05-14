#ifndef _UNISTD_H
#define _UNISTD_H

#include <stddef.h>
#include <stdint.h>
#include "syscall.h"

/* Minimal unistd.h for Aegis64 user-space */
static inline int read(int fd, void *buf, size_t count)
{
    return (int)syscall3(SYS_READ, (uint64_t)fd, (uint64_t)buf, count);
}

static inline int write(int fd, const void *buf, size_t count)
{
    return (int)syscall3(SYS_WRITE, (uint64_t)fd, (uint64_t)buf, count);
}

static inline int close(int fd)
{
    (void)fd;
    return 0;
}

static inline void sleep(unsigned int seconds)
{
    /* Simple busy-wait sleep approximation */
    for (unsigned int s = 0; s < seconds; s++) {
        for (volatile unsigned int i = 0; i < 50000000; i++);
    }
}

static inline void usleep(unsigned int usec)
{
    for (volatile unsigned int i = 0; i < usec * 50; i++);
}

#endif
