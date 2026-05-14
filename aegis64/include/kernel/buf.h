#ifndef AEGIS64_KERNEL_BUF_H
#define AEGIS64_KERNEL_BUF_H

#include <kernel/types.h>
#include <kernel/block.h>
#include <kernel/spinlock.h>

struct buf {
    int flags;
    uint32_t dev_id;
    uint64_t block_no;
    spinlock_t lock;
    uint32_t ref_count;
    struct buf *prev; /* LRU list */
    struct buf *next;
    uint8_t data[512];
};

#define B_VALID 0x2
#define B_DIRTY 0x4

void binit(void);
struct buf *bread(struct block_device *dev, uint64_t block_no);
void bwrite(struct buf *b);
void brelse(struct buf *b);

#endif
