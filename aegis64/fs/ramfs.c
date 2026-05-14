#include <fs/ramfs.h>
#include <fs/vfs.h>
#include <kernel/printk.h>
#include <lib/string.h>
#include <mm/slab.h>

/*
 * Simple in-memory filesystem for the Aegis64 kernel.
 *
 * Each ramfs_entry is either a file (with inline data pointer) or a
 * directory (with a child list). All nodes are allocated from the slab.
 */

#define RAMFS_MAX_CHILDREN 64

struct ramfs_entry {
    struct vfs_node node;
    void *data;
    uint64_t capacity;
    struct ramfs_entry *children[RAMFS_MAX_CHILDREN];
    uint32_t child_count;
};

static struct kmem_cache *ramfs_cache;
static struct ramfs_entry *ramfs_root;
static uint32_t next_inode = 1;

/* Forward declarations of vfs_ops implementations */
static int ramfs_read(struct vfs_node *n, uint64_t off, uint64_t sz, void *buf);
static int ramfs_write(struct vfs_node *n, uint64_t off, uint64_t sz, const void *buf);
static struct vfs_node *ramfs_lookup(struct vfs_node *dir, const char *name);
static int ramfs_readdir(struct vfs_node *dir, uint32_t index, struct dirent *out);
static struct vfs_node *ramfs_create(struct vfs_node *dir, const char *name, uint32_t type);

static struct vfs_ops ramfs_file_ops = {
    .read = ramfs_read,
    .write = ramfs_write,
    .lookup = NULL,
    .readdir = NULL,
    .create = NULL,
};

static struct vfs_ops ramfs_dir_ops = {
    .read = NULL,
    .write = NULL,
    .lookup = ramfs_lookup,
    .readdir = ramfs_readdir,
    .create = ramfs_create,
};

static struct ramfs_entry *alloc_entry(const char *name, uint32_t type)
{
    struct ramfs_entry *e = kmem_cache_alloc(ramfs_cache);
    if (!e) return NULL;

    memset(e, 0, sizeof(*e));

    size_t i;
    for (i = 0; i < VFS_NAME_MAX - 1 && name[i]; i++)
        e->node.name[i] = name[i];
    e->node.name[i] = '\0';

    e->node.type = type;
    e->node.inode = next_inode++;
    e->node.size = 0;
    e->node.ops = (type & VFS_DIR) ? &ramfs_dir_ops : &ramfs_file_ops;
    e->node.parent = NULL;
    e->node.private = e;
    e->data = NULL;
    e->capacity = 0;
    e->child_count = 0;

    return e;
}

static int ramfs_read(struct vfs_node *n, uint64_t off, uint64_t sz, void *buf)
{
    struct ramfs_entry *e = n->private;
    if (!e || !e->data) return 0;

    if (off >= n->size) return 0;
    if (off + sz > n->size) sz = n->size - off;

    memcpy(buf, (uint8_t *)e->data + off, sz);
    return (int)sz;
}

static int ramfs_write(struct vfs_node *n, uint64_t off, uint64_t sz, const void *buf)
{
    struct ramfs_entry *e = n->private;
    if (!e) return -1;

    uint64_t needed = off + sz;
    if (needed > e->capacity) {
        /* Grow the backing buffer */
        uint64_t new_cap = e->capacity ? e->capacity : 64;
        while (new_cap < needed) new_cap *= 2;
        if (new_cap > 4096) new_cap = ((needed + 4095) / 4096) * 4096;

        void *new_buf = kmalloc((size_t)new_cap);
        if (!new_buf) return -1;

        if (e->data && n->size > 0)
            memcpy(new_buf, e->data, (size_t)n->size);
        if (e->data)
            kfree(e->data);
        e->data = new_buf;
        e->capacity = new_cap;
    }

    memcpy((uint8_t *)e->data + off, buf, sz);
    if (off + sz > n->size)
        n->size = off + sz;

    return (int)sz;
}

static struct vfs_node *ramfs_lookup(struct vfs_node *dir, const char *name)
{
    struct ramfs_entry *d = dir->private;
    if (!d) return NULL;

    for (uint32_t i = 0; i < d->child_count; i++) {
        size_t nlen = strlen(name);
        size_t clen = strlen(d->children[i]->node.name);
        if (nlen == clen && memcmp(d->children[i]->node.name, name, nlen) == 0)
            return &d->children[i]->node;
    }

    return NULL;
}

static int ramfs_readdir(struct vfs_node *dir, uint32_t index, struct dirent *out)
{
    struct ramfs_entry *d = dir->private;
    if (!d || index >= d->child_count) return -1;

    struct ramfs_entry *child = d->children[index];
    memcpy(out->name, child->node.name, VFS_NAME_MAX);
    out->type = child->node.type;
    out->inode = child->node.inode;
    return 0;
}

static struct vfs_node *ramfs_create(struct vfs_node *dir, const char *name, uint32_t type)
{
    struct ramfs_entry *d = dir->private;
    if (!d || d->child_count >= RAMFS_MAX_CHILDREN) return NULL;

    struct ramfs_entry *e = alloc_entry(name, type);
    if (!e) return NULL;

    e->node.parent = dir;
    d->children[d->child_count++] = e;
    return &e->node;
}

/* Public API */

struct vfs_node *ramfs_create_file(struct vfs_node *dir, const char *name,
                                   const void *data, uint64_t size)
{
    struct vfs_node *node = ramfs_create(dir, name, VFS_FILE);
    if (!node) return NULL;
    if (data && size > 0)
        ramfs_write(node, 0, size, data);
    return node;
}

struct vfs_node *ramfs_create_dir(struct vfs_node *dir, const char *name)
{
    return ramfs_create(dir, name, VFS_DIR);
}

void ramfs_init(void)
{
    ramfs_cache = kmem_cache_create("ramfs_entry",
                                    sizeof(struct ramfs_entry),
                                    __alignof__(struct ramfs_entry));
    if (!ramfs_cache) {
        printk("ramfs: failed to create slab cache\n");
        return;
    }

    ramfs_root = alloc_entry("/", VFS_DIR);
    if (!ramfs_root) {
        printk("ramfs: failed to allocate root entry\n");
        return;
    }

    printk("ramfs: initialized\n");
}

struct vfs_node *ramfs_get_root(void)
{
    return ramfs_root ? &ramfs_root->node : NULL;
}
