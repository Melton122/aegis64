#include <kernel/buf.h>
#include <kernel/panic.h>
#include <kernel/printk.h>
#include <lib/string.h>

#define NBUF 100

static struct buf buf_pool[NBUF];
static struct buf bcache; /* Sentinel for LRU list */
static spinlock_t bcache_lock = SPINLOCK_INIT;

void binit(void)
{
    bcache.next = &bcache;
    bcache.prev = &bcache;
    
    for (int i = 0; i < NBUF; i++) {
        struct buf *b = &buf_pool[i];
        b->next = bcache.next;
        b->prev = &bcache;
        spinlock_init(&b->lock);
        bcache.next->prev = b;
        bcache.next = b;
    }
}

static struct buf *bget(struct block_device *dev, uint64_t block_no)
{
    struct buf *b;
    
    spinlock_acquire(&bcache_lock);
    
    /* Is the block already cached? */
    for (b = bcache.next; b != &bcache; b = b->next) {
        if (b->dev_id == dev->id && b->block_no == block_no) {
            b->ref_count++;
            spinlock_release(&bcache_lock);
            spinlock_acquire(&b->lock);
            return b;
        }
    }
    
    /* Not cached; recycle an unused buffer (LRU) */
    for (b = bcache.prev; b != &bcache; b = b->prev) {
        if (b->ref_count == 0 && (b->flags & B_DIRTY) == 0) {
            b->dev_id = dev->id;
            b->block_no = block_no;
            b->flags = 0;
            b->ref_count = 1;
            spinlock_release(&bcache_lock);
            spinlock_acquire(&b->lock);
            return b;
        }
    }
    
    panic("bget: no buffers");
}

struct buf *bread(struct block_device *dev, uint64_t block_no)
{
    struct buf *b = bget(dev, block_no);
    if (!(b->flags & B_VALID)) {
        if (dev->read_blocks(dev, block_no, 1, b->data) < 0) {
            panic("bread: read error");
        }
        b->flags |= B_VALID;
    }
    return b;
}

void bwrite(struct buf *b)
{
    /* Find the block device by id */
    extern struct block_device *block_get_by_id(uint32_t id);
    struct block_device *dev = block_get_by_id(b->dev_id);
    if (!dev) {
        panic("bwrite: unknown device");
    }

    if (dev->write_blocks(dev, b->block_no, 1, b->data) < 0) {
        panic("bwrite: write error");
    }

    b->flags |= B_VALID;
    b->flags &= ~B_DIRTY;
}

void brelse(struct buf *b)
{
    spinlock_release(&b->lock);
    
    spinlock_acquire(&bcache_lock);
    b->ref_count--;
    if (b->ref_count == 0) {
        /* Move to the head of LRU list (most recently used) */
        b->next->prev = b->prev;
        b->prev->next = b->next;
        b->next = bcache.next;
        b->prev = &bcache;
        bcache.next->prev = b;
        bcache.next = b;
    }
    spinlock_release(&bcache_lock);
}
