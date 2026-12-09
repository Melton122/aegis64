#ifndef AEGIS64_FS_CACHE_H
#define AEGIS64_FS_CACHE_H

#include <kernel/types.h>

struct vfs_node;

void vfs_cache_init(void);
struct vfs_node *vfs_cache_lookup(const char *path);
void vfs_cache_insert(const char *path, struct vfs_node *node);
void vfs_cache_invalidate(const char *path);
void vfs_cache_stats(uint64_t *hits, uint64_t *misses);

#endif
