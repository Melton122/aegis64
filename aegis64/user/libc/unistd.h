#ifndef _UNISTD_H
#define _UNISTD_H

#include <stddef.h>
#include <stdint.h>
#include "syscall.h"

typedef int pid_t;
typedef long off_t;
typedef unsigned int mode_t;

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
    return (int)syscall1(SYS_CLOSE, (uint64_t)fd);
}

static inline void sleep(unsigned int seconds)
{
    syscall1(SYS_SLEEP, (uint64_t)(seconds * 100));
}

static inline void usleep(unsigned int usec)
{
    uint64_t ticks = (usec + 9999) / 10000;
    if (ticks < 1) ticks = 1;
    syscall1(SYS_SLEEP, ticks);
}

static inline pid_t fork(void)
{
    return (pid_t)syscall0(SYS_FORK);
}

static inline int pipe(int pipefd[2])
{
    return (int)syscall1(SYS_PIPE, (uint64_t)(uintptr_t)pipefd);
}

static inline int dup2(int oldfd, int newfd)
{
    return (int)syscall2(SYS_DUP2, (uint64_t)oldfd, (uint64_t)newfd);
}

static inline int chdir(const char *path)
{
    return (int)syscall1(SYS_CHDIR, (uint64_t)(uintptr_t)path);
}

static inline char *getcwd(char *buf, size_t size)
{
    int r = (int)syscall2(SYS_GETCWD, (uint64_t)(uintptr_t)buf, (uint64_t)size);
    return r < 0 ? (void*)0 : buf;
}

static inline off_t lseek(int fd, off_t offset, int whence)
{
    (void)whence;
    return (off_t)syscall2(SYS_LSEEK, (uint64_t)fd, (uint64_t)offset);
}

static inline int unlink(const char *path)
{
    return (int)syscall1(SYS_UNLINK, (uint64_t)(uintptr_t)path);
}

static inline int mkdir(const char *path, mode_t mode)
{
    (void)mode;
    return (int)syscall1(SYS_MKDIR, (uint64_t)(uintptr_t)path);
}

struct utsname {
    char sysname[65];
    char nodename[65];
    char release[65];
    char version[65];
    char machine[65];
    char domainname[65];
};

static inline int uname(struct utsname *buf)
{
    return (int)syscall1(SYS_UNAME, (uint64_t)(uintptr_t)buf);
}

struct meminfo {
    uint64_t total;
    uint64_t free;
    uint64_t used;
};

static inline int meminfo(struct meminfo *buf)
{
    return (int)syscall1(SYS_MEMINFO, (uint64_t)(uintptr_t)buf);
}

struct ps_entry {
    uint32_t pid;
    char name[32];
    int state;
};

static inline int ps(struct ps_entry *entries, int max)
{
    return (int)syscall2(SYS_PS, (uint64_t)(uintptr_t)entries, (uint64_t)max);
}

static inline int reboot(int shutdown)
{
    return (int)syscall1(SYS_REBOOT, (uint64_t)shutdown);
}

#endif
