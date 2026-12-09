#ifndef USER_LIBC_DIRENT_H
#define USER_LIBC_DIRENT_H

#include <stddef.h>
#include <stdint.h>
#include "syscall.h"

#define DT_UNKNOWN 0
#define DT_REG     1
#define DT_DIR     2

typedef struct {
    int handle;
} DIR;

struct dirent {
    char d_name[256];
    uint32_t d_type;
    uint32_t d_ino;
};

static inline DIR *opendir(const char *path)
{
    static DIR fake_dir;
    fake_dir.handle = (int)syscall1(SYS_OPENDIR, (uint64_t)path);
    return &fake_dir;
}

static inline struct dirent *readdir(DIR *dir)
{
    static struct dirent dent;
    int ret = (int)syscall2(SYS_READDIR, (uint64_t)dir->handle, (uint64_t)&dent);
    if (ret < 0) return NULL;
    return &dent;
}

static inline int closedir(DIR *dir)
{
    (void)dir;
    return 0;
}

#endif
