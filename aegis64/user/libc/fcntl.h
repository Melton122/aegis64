#ifndef USER_LIBC_FCNTL_H
#define USER_LIBC_FCNTL_H

#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR   2

static inline int open(const char *path, int flags, ...)
{
    (void)path;
    (void)flags;
    return -1;
}

#endif
