#ifndef USER_LIBC_FCNTL_H
#define USER_LIBC_FCNTL_H

#include "syscall.h"
#include <stdint.h>

#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR   2

static inline int open(const char *path, int flags)
{
    return (int)syscall2(SYS_OPEN, (uint64_t)(uintptr_t)path, (uint64_t)flags);
}

struct dirent {
    char name[256];
};

static inline int opendir(const char *path)
{
    return (int)syscall1(SYS_OPENDIR, (uint64_t)(uintptr_t)path);
}

static inline int readdir(int fd, struct dirent *entry, int index)
{
    return (int)syscall3(SYS_READDIR, (uint64_t)fd, (uint64_t)(uintptr_t)entry, (uint64_t)index);
}

static inline int closedir(int fd)
{
    return close(fd);
}

static inline int kill(int pid, int sig)
{
    return (int)syscall2(SYS_KILL, (uint64_t)pid, (uint64_t)sig);
}

#endif
