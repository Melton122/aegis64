#ifndef AEGIS64_FS_FAT32_H
#define AEGIS64_FS_FAT32_H

#include <kernel/block.h>

int fat32_mount(struct block_device *dev, const char *mount_point);
void fat32_init(void);

#endif
