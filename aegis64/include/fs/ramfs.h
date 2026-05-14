#ifndef AEGIS64_FS_RAMFS_H
#define AEGIS64_FS_RAMFS_H

#include <fs/vfs.h>

void ramfs_init(void);
struct vfs_node *ramfs_get_root(void);
struct vfs_node *ramfs_create_file(struct vfs_node *dir, const char *name,
                                   const void *data, uint64_t size);
struct vfs_node *ramfs_create_dir(struct vfs_node *dir, const char *name);

#endif
