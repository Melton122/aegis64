#ifndef AEGIS64_FS_EXT2_H
#define AEGIS64_FS_EXT2_H

#include <kernel/types.h>
#include <kernel/block.h>
#include <fs/vfs.h>

void ext2_init(void);
struct vfs_node *ext2_mount(struct block_device *dev);

#endif
