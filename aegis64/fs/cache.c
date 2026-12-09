#include <fs/vfs.h>
#include <kernel/printk.h>
#include <kernel/spinlock.h>
#include <mm/slab.h>
#include <lib/string.h>

#define DCACHE_SIZE 256

struct dentry_cache_entry {
    char path[VFS_PATH_MAX];
    struct vfs_node *node;
    int used;
    uint64_t last_access;
};

static struct dentry_cache_entry dcache[DCACHE_SIZE];
static spinlock_t dcache_lock = SPINLOCK_INIT;
static uint64_t dcache_hits;
static uint64_t dcache_misses;

void vfs_cache_init(void)
{
    memset(dcache, 0, sizeof(dcache));
    dcache_hits = 0;
    dcache_misses = 0;
    printk("vfs: dentry cache initialized (%d entries)\n", DCACHE_SIZE);
}

struct vfs_node *vfs_cache_lookup(const char *path)
{
    spinlock_acquire(&dcache_lock);

    for (int i = 0; i < DCACHE_SIZE; i++) {
        if (dcache[i].used && strcmp(dcache[i].path, path) == 0) {
            dcache[i].last_access = dcache_hits + dcache_misses;
            dcache_hits++;
            spinlock_release(&dcache_lock);
            return dcache[i].node;
        }
    }

    dcache_misses++;
    spinlock_release(&dcache_lock);
    return NULL;
}

void vfs_cache_insert(const char *path, struct vfs_node *node)
{
    spinlock_acquire(&dcache_lock);

    /* Find empty slot or evict LRU */
    int slot = -1;
    uint64_t oldest = ~0ULL;

    for (int i = 0; i < DCACHE_SIZE; i++) {
        if (!dcache[i].used) {
            slot = i;
            break;
        }
        if (dcache[i].last_access < oldest) {
            oldest = dcache[i].last_access;
            slot = i;
        }
    }

    if (slot >= 0) {
        strncpy(dcache[slot].path, path, VFS_PATH_MAX - 1);
        dcache[slot].path[VFS_PATH_MAX - 1] = '\0';
        dcache[slot].node = node;
        dcache[slot].used = 1;
        dcache[slot].last_access = dcache_hits + dcache_misses;
    }

    spinlock_release(&dcache_lock);
}

void vfs_cache_invalidate(const char *path)
{
    spinlock_acquire(&dcache_lock);

    for (int i = 0; i < DCACHE_SIZE; i++) {
        if (dcache[i].used && strcmp(dcache[i].path, path) == 0) {
            dcache[i].used = 0;
            break;
        }
    }

    spinlock_release(&dcache_lock);
}

void vfs_cache_stats(uint64_t *hits, uint64_t *misses)
{
    *hits = dcache_hits;
    *misses = dcache_misses;
}
