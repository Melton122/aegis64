#include <fs/vfs.h>
#include <mm/slab.h>
#include <lib/string.h>

#define CACHE_SIZE 128

struct cache_entry {
    char path[256];
    struct vfs_node *node;
};

static struct cache_entry dentry_cache[CACHE_SIZE];
static int next_cache_idx = 0;

void vfs_cache_init(void)
{
    memset(dentry_cache, 0, sizeof(dentry_cache));
}

struct vfs_node *vfs_cache_lookup(const char *path)
{
    for (int i = 0; i < CACHE_SIZE; i++) {
        if (dentry_cache[i].node && strcmp(dentry_cache[i].path, path) == 0) {
            return dentry_cache[i].node;
        }
    }
    return NULL;
}

void vfs_cache_insert(const char *path, struct vfs_node *node)
{
    strncpy(dentry_cache[next_cache_idx].path, path, 255);
    dentry_cache[next_cache_idx].node = node;
    next_cache_idx = (next_cache_idx + 1) % CACHE_SIZE;
}
