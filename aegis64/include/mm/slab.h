#ifndef AEGIS64_MM_SLAB_H
#define AEGIS64_MM_SLAB_H

#include <kernel/spinlock.h>
#include <kernel/types.h>
#include <lib/list.h>

#define SLAB_NAME_MAX 32

struct kmem_cache {
    char name[SLAB_NAME_MAX];
    size_t object_size;
    size_t align;
    size_t slab_order;
    size_t objects_per_slab;
    size_t colour_range;
    size_t colour_next;

    struct list_head slabs_full;
    struct list_head slabs_partial;
    struct list_head slabs_free;

    uint64_t total_allocs;
    uint64_t total_frees;
    uint64_t active_objects;
    uint64_t total_slabs;

    struct list_head cache_node;
    spinlock_t lock;
};

struct slab {
    struct list_head node;
    struct kmem_cache *cache;
    void *base;
    uint64_t phys;
    uint32_t in_use;
    uint32_t total;
    void *free_list;
};

void slab_init(void);

struct kmem_cache *kmem_cache_create(const char *name, size_t size,
                                     size_t align);
void kmem_cache_destroy(struct kmem_cache *cache);
void *kmem_cache_alloc(struct kmem_cache *cache);
void kmem_cache_free(struct kmem_cache *cache, void *obj);

void *kmalloc(size_t size);
void kfree(void *ptr);

void slab_dump_caches(void);

#endif
