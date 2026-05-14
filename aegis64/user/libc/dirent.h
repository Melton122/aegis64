#ifndef USER_LIBC_DIRENT_H
#define USER_LIBC_DIRENT_H

#include <stddef.h>

#define DT_UNKNOWN 0
#define DT_REG     1
#define DT_DIR     2

typedef struct DIR {
    int unused;
} DIR;

struct dirent {
    char d_name[256];
    unsigned char d_type;
};

static inline DIR *opendir(const char *path)
{
    (void)path;
    return NULL;
}

static inline struct dirent *readdir(DIR *dir)
{
    (void)dir;
    return NULL;
}

static inline int closedir(DIR *dir)
{
    (void)dir;
    return 0;
}

#endif
