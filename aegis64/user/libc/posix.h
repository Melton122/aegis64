#ifndef USER_LIBC_POSIX_H
#define USER_LIBC_POSIX_H

#include <stdint.h>
#include <stddef.h>
#include "syscall.h"

/* POSIX types */
typedef int pid_t;
typedef int ssize_t;
typedef uint32_t uid_t;
typedef uint32_t gid_t;
typedef uint32_t mode_t;
typedef int64_t off_t;

/* File modes */
#define S_IRWXU 00700
#define S_IRUSR 00400
#define S_IWUSR 00200
#define S_IXUSR 00100
#define S_IRWXG 00070
#define S_IRGRP 00040
#define S_IWGRP 00020
#define S_IXGRP 00010
#define S_IRWXO 00007
#define S_IROTH 00004
#define S_IWOTH 00002
#define S_IXOTH 00001

#define S_ISDIR(m)  (((m) & 0170000) == 0040000)
#define S_ISREG(m)  (((m) & 0170000) == 0100000)

/* File open flags */
#define O_CREAT    0100
#define O_TRUNC    01000
#define O_APPEND   02000
#define O_NONBLOCK 04000

/* whence values for lseek */
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

/* Error numbers */
#define ENOENT  2
#define EIO     5
#define EBADF   9
#define ENOMEM  12
#define EACCES  13
#define EEXIST  17
#define ENOTDIR 20
#define EISDIR  21
#define EINVAL  22
#define EMFILE  24
#define ENOSPC  28
#define EPIPE   32

static int errno = 0;

/* Process management */
static inline pid_t getpid(void)
{
    return (pid_t)syscall0(SYS_GETPID);
}

static inline pid_t fork(void)
{
    /* Not implemented */
    return -1;
}

static inline int execve(const char *path, char *const argv[], char *const envp[])
{
    (void)argv; (void)envp;
    return (int)syscall1(SYS_EXEC, (uint64_t)path);
}

static inline pid_t waitpid(pid_t pid, int *status, int options)
{
    (void)status; (void)options;
    return (pid_t)syscall1(SYS_WAIT, (uint64_t)pid);
}

static inline void _exit(int status)
{
    syscall1(SYS_EXIT, (uint64_t)status);
}

/* Signal handling */
typedef void (*sighandler_t)(int);

static inline sighandler_t signal(int signum, sighandler_t handler)
{
    syscall2(SYS_SIGNAL, (uint64_t)signum, (uint64_t)handler);
    return handler;
}

static inline int kill(pid_t pid, int sig)
{
    return (int)syscall2(SYS_KILL, (uint64_t)pid, (uint64_t)sig);
}

/* File operations */
static inline ssize_t read_fd(int fd, void *buf, size_t count)
{
    return (ssize_t)syscall3(SYS_READ, (uint64_t)fd, (uint64_t)buf, count);
}

static inline ssize_t write_fd(int fd, const void *buf, size_t count)
{
    return (ssize_t)syscall3(SYS_WRITE, (uint64_t)fd, (uint64_t)buf, count);
}

static inline int close_fd(int fd)
{
    return (int)syscall1(SYS_CLOSE, (uint64_t)fd);
}

static inline off_t lseek(int fd, off_t offset, int whence)
{
    (void)fd; (void)offset; (void)whence;
    return -1;
}

/* Memory management */
static inline void *mmap_addr(void *addr, size_t length, int prot, int flags, int fd, off_t offset)
{
    (void)prot; (void)fd; (void)offset;
    uint64_t mmap_flags = 0;
    if (flags & MAP_ANONYMOUS) mmap_flags |= 0x40;
    return (void *)syscall3(SYS_MMAP, length, (uint64_t)addr, mmap_flags);
}

static inline int munmap_addr(void *addr, size_t length)
{
    return (int)syscall2(SYS_MUNMAP, (uint64_t)addr, length);
}

#define MAP_ANONYMOUS 0x20
#define MAP_PRIVATE   0x02
#define MAP_SHARED    0x01
#define PROT_READ     0x1
#define PROT_WRITE    0x2
#define PROT_EXEC     0x4

/* Time */
static inline unsigned int sleep_posix(unsigned int seconds)
{
    syscall1(SYS_SLEEP, (uint64_t)(seconds * 100));
    return 0;
}

/* Pipe */
static inline int pipe(int pipefd[2])
{
    (void)pipefd;
    return -1;
}

#endif
