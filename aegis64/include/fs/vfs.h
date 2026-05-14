#ifndef AEGIS64_FS_VFS_H
#define AEGIS64_FS_VFS_H

#include <kernel/types.h>

#define VFS_NAME_MAX 128
#define VFS_PATH_MAX 512

#define VFS_FILE   0x01
#define VFS_DIR    0x02

/* Forward declarations */
struct vfs_node;
struct vfs_ops;

struct dirent {
    char name[VFS_NAME_MAX];
    uint32_t type;
    uint32_t inode;
};

struct vfs_ops {
    int (*read)(struct vfs_node *node, uint64_t offset, uint64_t size, void *buf);
    int (*write)(struct vfs_node *node, uint64_t offset, uint64_t size, const void *buf);
    struct vfs_node *(*lookup)(struct vfs_node *dir, const char *name);
    int (*readdir)(struct vfs_node *dir, uint32_t index, struct dirent *out);
    struct vfs_node *(*create)(struct vfs_node *dir, const char *name, uint32_t type);
};

struct vfs_node {
    char name[VFS_NAME_MAX];
    uint32_t type;
    uint32_t inode;
    uint64_t size;
    struct vfs_ops *ops;
    struct vfs_node *parent;
    void *private;
};

void vfs_init(void);

/* Mount a filesystem's root node at the given path */
int vfs_mount(const char *path, struct vfs_node *root);
int vfs_mknod(const char *path, uint8_t type, uint32_t dev);
int vfs_pipe(struct vfs_node **master, struct vfs_node **slave);

/* Core VFS operations */
struct vfs_node *vfs_lookup(const char *path);
int vfs_read(struct vfs_node *node, uint64_t offset, uint64_t size, void *buf);
int vfs_write(struct vfs_node *node, uint64_t offset, uint64_t size, const void *buf);
int vfs_readdir(struct vfs_node *dir, uint32_t index, struct dirent *out);

#endif
