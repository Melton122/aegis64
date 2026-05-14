#ifndef AEGIS64_KERNEL_BLOCK_H
#define AEGIS64_KERNEL_BLOCK_H

#include <kernel/types.h>

struct block_device {
    char name[32];
    uint32_t id;
    uint64_t block_size;
    uint64_t total_blocks;
    void *priv;
    
    int (*read_blocks)(struct block_device *dev, uint64_t lba, uint32_t count, void *buf);
    int (*write_blocks)(struct block_device *dev, uint64_t lba, uint32_t count, const void *buf);
};

void block_register(struct block_device *dev);
struct block_device *block_get(const char *name);

#endif
