#include <mm/swap.h>
#include <kernel/spinlock.h>
#include <kernel/printk.h>
#include <lib/string.h>
#include <mm/vmm.h>
#include <mm/pmm.h>

#define MAX_SWAP_PAGES 1024

struct swap_slot {
    uint64_t phys_addr;
    uint64_t lru_tick;
    int used;
};

static struct block_device *swap_dev;
static uint64_t swap_bitmap[MAX_SWAP_PAGES / 64];
static struct swap_slot swap_slots[MAX_SWAP_PAGES];
static spinlock_t swap_lock = SPINLOCK_INIT;
static uint64_t swap_ticks;

void swap_init(struct block_device *dev)
{
    swap_dev = dev;
    memset(swap_bitmap, 0, sizeof(swap_bitmap));
    memset(swap_slots, 0, sizeof(swap_slots));
    swap_ticks = 0;
    printk("swap: initialized on device %s (%d slots)\n", dev->name, MAX_SWAP_PAGES);
}

/* Evict the least-recently-used swapped page */
static int swap_evict_lru(void)
{
    int oldest_idx = -1;
    uint64_t oldest_tick = ~0ULL;

    for (int i = 0; i < MAX_SWAP_PAGES; i++) {
        if (swap_slots[i].used && swap_slots[i].lru_tick < oldest_tick) {
            oldest_tick = swap_slots[i].lru_tick;
            oldest_idx = i;
        }
    }

    if (oldest_idx >= 0) {
        swap_bitmap[oldest_idx / 64] &= ~(1ULL << (oldest_idx % 64));
        swap_slots[oldest_idx].used = 0;
    }

    return oldest_idx;
}

int swap_out(void *phys_addr, uint64_t *swap_id)
{
    spinlock_acquire(&swap_lock);

    /* Find a free slot */
    for (int i = 0; i < MAX_SWAP_PAGES; i++) {
        if (!(swap_bitmap[i / 64] & (1ULL << (i % 64)))) {
            swap_bitmap[i / 64] |= (1ULL << (i % 64));
            swap_slots[i].phys_addr = (uint64_t)(uintptr_t)phys_addr;
            swap_slots[i].lru_tick = swap_ticks++;
            swap_slots[i].used = 1;
            *swap_id = i;
            spinlock_release(&swap_lock);

            /* Write 8 blocks (4KB) starting at i * 8 */
            if (swap_dev->write_blocks(swap_dev, i * 8, 8,
                                       (const void *)phys_to_virt((uintptr_t)phys_addr)) < 0) {
                spinlock_acquire(&swap_lock);
                swap_bitmap[i / 64] &= ~(1ULL << (i % 64));
                swap_slots[i].used = 0;
                spinlock_release(&swap_lock);
                return -1;
            }
            return 0;
        }
    }

    /* No free slot — evict LRU */
    int slot = swap_evict_lru();
    if (slot < 0) {
        spinlock_release(&swap_lock);
        return -1;
    }

    swap_bitmap[slot / 64] |= (1ULL << (slot % 64));
    swap_slots[slot].phys_addr = (uint64_t)(uintptr_t)phys_addr;
    swap_slots[slot].lru_tick = swap_ticks++;
    swap_slots[slot].used = 1;
    *swap_id = slot;
    spinlock_release(&swap_lock);

    if (swap_dev->write_blocks(swap_dev, slot * 8, 8,
                               (const void *)phys_to_virt((uintptr_t)phys_addr)) < 0) {
        spinlock_acquire(&swap_lock);
        swap_bitmap[slot / 64] &= ~(1ULL << (slot % 64));
        swap_slots[slot].used = 0;
        spinlock_release(&swap_lock);
        return -1;
    }
    return 0;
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
    swap_slots[swap_id].used = 0;
    spinlock_release(&swap_lock);

    return 0;
}

void swap_free(uint64_t swap_id)
{
    if (swap_id >= MAX_SWAP_PAGES) return;

    spinlock_acquire(&swap_lock);
    swap_bitmap[swap_id / 64] &= ~(1ULL << (swap_id % 64));
    swap_slots[swap_id].used = 0;
    spinlock_release(&swap_lock);
}

int swap_is_used(uint64_t swap_id)
{
    if (swap_id >= MAX_SWAP_PAGES) return 0;
    return (swap_bitmap[swap_id / 64] >> (swap_id % 64)) & 1;
}
