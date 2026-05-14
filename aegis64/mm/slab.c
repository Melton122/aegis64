#include <kernel/layout.h>
#include <kernel/panic.h>
#include <kernel/printk.h>
#include <lib/list.h>
#include <lib/string.h>
#include <mm/pmm.h>
#include <mm/slab.h>
#include <mm/vmm.h>

/*
 * Slab allocator for the Aegis64 kernel.
 *
 * Each kmem_cache manages objects of a fixed size. Slabs are backed by
 * one or more PMM pages (order-0 for small objects, higher orders for
 * larger objects). Each slab has a header stored at the beginning of the
 * slab page(s). The remaining space is carved into equally-sized object
 * slots, linked together via an embedded free-pointer.
 *
 * kmalloc/kfree provide a generic interface using a set of size-class
 * caches (powers of two from 8 to 4096 bytes).
 */

#define SLAB_HEADER_SIZE   ((sizeof(struct slab) + 63) & ~63ULL)

static struct list_head all_caches = LIST_HEAD_INIT(all_caches);
static spinlock_t slab_global_lock = SPINLOCK_INIT;

/* ---------- bootstrap cache for struct kmem_cache itself ---------- */

#define BOOT_CACHE_COUNT 32
static struct kmem_cache boot_cache_pool[BOOT_CACHE_COUNT];
static uint32_t boot_cache_used = 0;

static struct kmem_cache cache_cache;

static int bootstrap_done = 0;

/* ---------- generic size-class caches for kmalloc ---------- */

#define KMALLOC_MIN_SHIFT 3   /* 8 bytes   */
#define KMALLOC_MAX_SHIFT 16  /* 65536 bytes */
#define KMALLOC_CACHE_COUNT (KMALLOC_MAX_SHIFT - KMALLOC_MIN_SHIFT + 1)

static struct kmem_cache *kmalloc_caches[KMALLOC_CACHE_COUNT];

/* ---------- helpers ---------- */

static size_t align_up(size_t val, size_t align)
{
    return (val + align - 1) & ~(align - 1);
}

static size_t compute_slab_order(size_t obj_size)
{
    /*
     * Pick the smallest PMM order that gives us at least 8 objects per
     * slab (or at least 1 for very large objects).
     */
    for (size_t order = 0; order <= MAX_ORDER; order++) {
        size_t slab_bytes = PAGE_SIZE << order;
        size_t usable = slab_bytes - SLAB_HEADER_SIZE;
        size_t count = usable / obj_size;
        if (count >= 8 || order == MAX_ORDER)
            return order;
    }
    return 0;
}

static void cache_init(struct kmem_cache *c, const char *name,
                        size_t size, size_t align)
{
    size_t i;

    for (i = 0; i < SLAB_NAME_MAX - 1 && name[i]; i++)
        c->name[i] = name[i];
    c->name[i] = '\0';

    if (align < sizeof(void *))
        align = sizeof(void *);

    c->object_size = align_up(size, align);
    c->align = align;
    c->slab_order = compute_slab_order(c->object_size);

    size_t slab_bytes = PAGE_SIZE << c->slab_order;
    c->objects_per_slab = (slab_bytes - SLAB_HEADER_SIZE) / c->object_size;

    c->colour_range = (slab_bytes - SLAB_HEADER_SIZE -
                       c->objects_per_slab * c->object_size);
    c->colour_next = 0;

    list_init(&c->slabs_full);
    list_init(&c->slabs_partial);
    list_init(&c->slabs_free);

    c->total_allocs = 0;
    c->total_frees = 0;
    c->active_objects = 0;
    c->total_slabs = 0;

    spinlock_init(&c->lock);

    list_init(&c->cache_node);
}

/* ---------- slab operations ---------- */

static struct slab *slab_create(struct kmem_cache *cache)
{
    void *phys_page = pmm_alloc_pages((int)cache->slab_order);
    if (!phys_page)
        return NULL;

    uint64_t phys = (uint64_t)(uintptr_t)phys_page;
    void *base = (void *)(PHYS_DIRECT_MAP_BASE + phys);

    struct slab *s = (struct slab *)base;
    list_init(&s->node);
    s->cache = cache;
    s->base = (void *)((uintptr_t)base + SLAB_HEADER_SIZE + cache->colour_next);
    s->phys = phys;
    s->in_use = 0;
    s->total = (uint32_t)cache->objects_per_slab;

    /* Advance colour offset for next slab */
    if (cache->colour_range > 0) {
        cache->colour_next += cache->align;
        if (cache->colour_next > cache->colour_range)
            cache->colour_next = 0;
    }

    /* Build the free list through the object slots */
    void *obj = s->base;
    s->free_list = obj;
    for (uint32_t i = 0; i < s->total - 1; i++) {
        void *next = (void *)((uintptr_t)obj + cache->object_size);
        *(void **)obj = next;
        obj = next;
    }
    *(void **)obj = NULL;

    cache->total_slabs++;
    return s;
}

static void slab_destroy(struct kmem_cache *cache, struct slab *s)
{
    list_del(&s->node);
    pmm_free_pages((void *)(uintptr_t)s->phys, (int)cache->slab_order);
    cache->total_slabs--;
}

static void *slab_alloc_obj(struct slab *s)
{
    if (!s->free_list)
        return NULL;

    void *obj = s->free_list;
    s->free_list = *(void **)obj;
    s->in_use++;
    return obj;
}

static void slab_free_obj(struct slab *s, void *obj)
{
    *(void **)obj = s->free_list;
    s->free_list = obj;
    s->in_use--;
}

static struct slab *find_slab_for_obj(struct kmem_cache *cache, void *obj)
{
    uintptr_t addr = (uintptr_t)obj;
    size_t slab_bytes = PAGE_SIZE << cache->slab_order;

    /* Check partial slabs */
    struct list_head *pos;
    list_for_each(pos, &cache->slabs_partial) {
        struct slab *s = container_of(pos, struct slab, node);
        uintptr_t slab_start = (uintptr_t)s;
        if (addr >= slab_start && addr < slab_start + slab_bytes)
            return s;
    }

    /* Check full slabs */
    list_for_each(pos, &cache->slabs_full) {
        struct slab *s = container_of(pos, struct slab, node);
        uintptr_t slab_start = (uintptr_t)s;
        if (addr >= slab_start && addr < slab_start + slab_bytes)
            return s;
    }

    return NULL;
}

/* ---------- kmem_cache public API ---------- */

struct kmem_cache *kmem_cache_create(const char *name, size_t size,
                                     size_t align)
{
    struct kmem_cache *c;

    if (!bootstrap_done) {
        if (boot_cache_used >= BOOT_CACHE_COUNT)
            panic("slab: boot cache pool exhausted");
        c = &boot_cache_pool[boot_cache_used++];
    } else {
        c = kmem_cache_alloc(&cache_cache);
        if (!c)
            return NULL;
    }

    cache_init(c, name, size, align);
    spinlock_acquire(&slab_global_lock);
    list_add_tail(&c->cache_node, &all_caches);
    spinlock_release(&slab_global_lock);
    return c;
}

void kmem_cache_destroy(struct kmem_cache *cache)
{
    struct list_head *pos, *tmp;

    if (cache->active_objects) {
        printk("slab: WARNING destroying cache '%s' with %lu active objects\n",
               cache->name, (unsigned long)cache->active_objects);
    }

    list_for_each_safe(pos, tmp, &cache->slabs_free) {
        slab_destroy(cache, container_of(pos, struct slab, node));
    }
    list_for_each_safe(pos, tmp, &cache->slabs_partial) {
        slab_destroy(cache, container_of(pos, struct slab, node));
    }
    list_for_each_safe(pos, tmp, &cache->slabs_full) {
        slab_destroy(cache, container_of(pos, struct slab, node));
    }

    spinlock_acquire(&slab_global_lock);
    list_del(&cache->cache_node);
    spinlock_release(&slab_global_lock);

    if (bootstrap_done)
        kmem_cache_free(&cache_cache, cache);
}

void *kmem_cache_alloc(struct kmem_cache *cache)
{
    struct slab *s = NULL;
    void *obj;

    spinlock_acquire(&cache->lock);

    /* Try to allocate from a partial slab first */
    if (!list_empty(&cache->slabs_partial)) {
        s = container_of(cache->slabs_partial.next, struct slab, node);
    }

    /* Try a free slab */
    if (!s && !list_empty(&cache->slabs_free)) {
        s = container_of(cache->slabs_free.next, struct slab, node);
        list_del(&s->node);
        list_add(&s->node, &cache->slabs_partial);
    }

    /* Grow: allocate a new slab */
    if (!s) {
        s = slab_create(cache);
        if (!s)
            return NULL;
        list_add(&s->node, &cache->slabs_partial);
    }

    obj = slab_alloc_obj(s);
    if (!obj)
        return NULL;

    cache->active_objects++;
    cache->total_allocs++;

    /* Move slab to full list if exhausted */
    if (s->in_use == s->total) {
        list_del(&s->node);
        list_add(&s->node, &cache->slabs_full);
    }

    spinlock_release(&cache->lock);
    return obj;
}

void kmem_cache_free(struct kmem_cache *cache, void *obj)
{
    if (!obj)
        return;

    spinlock_acquire(&cache->lock);

    struct slab *s = find_slab_for_obj(cache, obj);
    if (!s) {
        printk("slab: free of %p failed, object not found in cache '%s'\n",
               obj, cache->name);
        return;
    }

    int was_full = (s->in_use == s->total);
    slab_free_obj(s, obj);

    cache->active_objects--;
    cache->total_frees++;

    if (was_full) {
        list_del(&s->node);
        list_add(&s->node, &cache->slabs_partial);
    }

    if (s->in_use == 0) {
        list_del(&s->node);
        list_add(&s->node, &cache->slabs_free);
    }

    spinlock_release(&cache->lock);
}

/* ---------- kmalloc / kfree ---------- */

static int size_to_index(size_t size)
{
    int idx = 0;
    size_t bucket = 1ULL << KMALLOC_MIN_SHIFT;

    while (bucket < size && idx < KMALLOC_CACHE_COUNT - 1) {
        bucket <<= 1;
        idx++;
    }

    return idx;
}

void *kmalloc(size_t size)
{
    if (size == 0)
        return NULL;

    if (size > (1ULL << KMALLOC_MAX_SHIFT)) {
        printk("slab: kmalloc(%lu) too large\n", (unsigned long)size);
        return NULL;
    }

    int idx = size_to_index(size);
    return kmem_cache_alloc(kmalloc_caches[idx]);
}

void kfree(void *ptr)
{
    if (!ptr)
        return;

    /*
     * Determine which kmalloc cache this object belongs to by checking
     * each size-class cache.
     */
    for (int i = 0; i < KMALLOC_CACHE_COUNT; i++) {
        struct kmem_cache *cache = kmalloc_caches[i];
        struct slab *s = find_slab_for_obj(cache, ptr);
        if (s) {
            kmem_cache_free(cache, ptr);
            return;
        }
    }

    printk("slab: kfree(%p) object not found in any cache\n", ptr);
}

/* ---------- init & debug ---------- */

void slab_dump_caches(void)
{
    struct list_head *pos;

    printk("slab: cache dump\n");
    list_for_each(pos, &all_caches) {
        struct kmem_cache *c = container_of(pos, struct kmem_cache, cache_node);
        printk("slab: %-16s obj=%lu align=%lu order=%lu objs/slab=%lu "
               "slabs=%lu active=%lu allocs=%lu frees=%lu\n",
               c->name,
               (unsigned long)c->object_size,
               (unsigned long)c->align,
               (unsigned long)c->slab_order,
               (unsigned long)c->objects_per_slab,
               (unsigned long)c->total_slabs,
               (unsigned long)c->active_objects,
               (unsigned long)c->total_allocs,
               (unsigned long)c->total_frees);
    }
}

void slab_init(void)
{
    static const char *names[] = {
        "kmalloc-8",    "kmalloc-16",   "kmalloc-32",   "kmalloc-64",
        "kmalloc-128",  "kmalloc-256",  "kmalloc-512",  "kmalloc-1024",
        "kmalloc-2048", "kmalloc-4096", "kmalloc-8192", "kmalloc-16384",
        "kmalloc-32768","kmalloc-65536"
    };

    /* Bootstrap: initialise the cache_cache manually so we can allocate
       kmem_cache structures from it later */
    cache_init(&cache_cache, "kmem_cache", sizeof(struct kmem_cache),
               __alignof__(struct kmem_cache));
    list_add_tail(&cache_cache.cache_node, &all_caches);

    /* Create the generic size-class caches */
    for (int i = 0; i < KMALLOC_CACHE_COUNT; i++) {
        size_t sz = 1ULL << (KMALLOC_MIN_SHIFT + i);
        kmalloc_caches[i] = kmem_cache_create(names[i], sz, sz < 16 ? 8 : 16);
        if (!kmalloc_caches[i])
            panic("slab: failed to create kmalloc cache");
    }

    bootstrap_done = 1;

    printk("slab: initialized %d size-class caches (%lu - %lu bytes)\n",
           KMALLOC_CACHE_COUNT,
           (unsigned long)(1ULL << KMALLOC_MIN_SHIFT),
           (unsigned long)(1ULL << KMALLOC_MAX_SHIFT));
}
