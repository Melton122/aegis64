#include <mm/swap.h>
#include <kernel/spinlock.h>
#include <kernel/printk.h>
#include <lib/string.h>
#include <mm/vmm.h>

#define MAX_SWAP_PAGES 1024

static struct block_device *swap_dev;
static uint64_t swap_bitmap[MAX_SWAP_PAGES / 64];
static spinlock_t swap_lock = SPINLOCK_INIT;

void swap_init(struct block_device *dev)
{
    swap_dev = dev;
    memset(swap_bitmap, 0, sizeof(swap_bitmap));
    printk("swap: initialized on device %s\n", dev->name);
}

int swap_out(void *phys_addr, uint64_t *swap_id)
{
    spinlock_acquire(&swap_lock);
    for (int i = 0; i < MAX_SWAP_PAGES; i++) {
        if (!(swap_bitmap[i / 64] & (1ULL << (i % 64)))) {
            swap_bitmap[i / 64] |= (1ULL << (i % 64));
            *swap_id = i;
            spinlock_release(&swap_lock);
            
            /* Write 8 blocks (4KB) starting at i * 8 */
            if (swap_dev->write_blocks(swap_dev, i * 8, 8,
                                       (const void *)phys_to_virt((uintptr_t)phys_addr)) < 0) {
                return -1;
            }
            return 0;
        }
    }
    spinlock_release(&swap_lock);
    return -1;
}

int swap_in(uint64_t swap_id, void *phys_addr)
{
    if (swap_id >= MAX_SWAP_PAGES) return -1;
    
    if (swap_dev->read_blocks(swap_dev, swap_id * 8, 8,
                              (void *)phys_to_virt((uintptr_t)phys_addr)) < 0) {
        return -1;
    }
    
    spinlock_acquire(&swap_lock);
    swap_bitmap[swap_id / 64] &= ~(1ULL << (swap_id % 64));
    spinlock_release(&swap_lock);
    
    return 0;
}
