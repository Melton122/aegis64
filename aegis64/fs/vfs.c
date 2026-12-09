#include <fs/vfs.h>
#include <kernel/printk.h>
#include <lib/string.h>

#define VFS_MOUNT_MAX 16

struct vfs_mount {
    char path[VFS_PATH_MAX];
    struct vfs_node *root;
};

static struct vfs_mount mounts[VFS_MOUNT_MAX];
static uint32_t mount_count;

/* Dentry cache */
extern void vfs_cache_init(void);
extern struct vfs_node *vfs_cache_lookup(const char *path);
extern void vfs_cache_insert(const char *path, struct vfs_node *node);

void vfs_init(void)
{
    mount_count = 0;
    memset(mounts, 0, sizeof(mounts));
    vfs_cache_init();
    printk("vfs: initialized\n");
}

static size_t path_component(const char *path, char *buf, size_t buf_size)
{
    size_t i = 0;
    while (*path == '/') path++;
    while (*path && *path != '/' && i < buf_size - 1) {
        buf[i++] = *path++;
    }
    buf[i] = '\0';
    return i;
}

int vfs_mount(const char *path, struct vfs_node *root)
{
    if (mount_count >= VFS_MOUNT_MAX)
        return -1;

    size_t len = strlen(path);
    if (len >= VFS_PATH_MAX)
        return -1;

    memcpy(mounts[mount_count].path, path, len + 1);
    mounts[mount_count].root = root;
    mount_count++;

    printk("vfs: mounted at '%s'\n", path);
    return 0;
}

static struct vfs_node *find_mount(const char *path, const char **remainder)
{
    int best = -1;
    size_t best_len = 0;

    for (uint32_t i = 0; i < mount_count; i++) {
        size_t mlen = strlen(mounts[i].path);
        if (mlen > strlen(path))
            continue;
        if (memcmp(path, mounts[i].path, mlen) != 0)
            continue;
        if (mlen > 1 && path[mlen] != '\0' && path[mlen] != '/')
            continue;
        if (mlen > best_len) {
            best_len = mlen;
            best = (int)i;
        }
    }

    if (best < 0)
        return NULL;

    *remainder = path + best_len;
    while (**remainder == '/') (*remainder)++;
    return mounts[best].root;
}

struct vfs_node *vfs_lookup(const char *path)
{
    /* Check dentry cache first */
    struct vfs_node *cached = vfs_cache_lookup(path);
    if (cached) return cached;

    const char *rest;
    struct vfs_node *node = find_mount(path, &rest);

    if (!node)
        return NULL;

    /* Cache the mount root */
    vfs_cache_insert(path, node);

    while (*rest) {
        char component[VFS_NAME_MAX];
        size_t len = path_component(rest, component, sizeof(component));
        if (len == 0)
            break;

        if (!(node->type & VFS_DIR) || !node->ops || !node->ops->lookup)
            return NULL;

        node = node->ops->lookup(node, component);
        if (!node)
            return NULL;

        /* Cache resolved path */
        vfs_cache_insert(path, node);

        rest += len;
        while (*rest == '/') rest++;
    }

    return node;
}

int vfs_read(struct vfs_node *node, uint64_t offset, uint64_t size, void *buf)
{
    if (!node || !node->ops || !node->ops->read)
        return -1;
    return node->ops->read(node, offset, size, buf);
}

int vfs_write(struct vfs_node *node, uint64_t offset, uint64_t size, const void *buf)
{
    if (!node || !node->ops || !node->ops->write)
        return -1;
    return node->ops->write(node, offset, size, buf);
}

int vfs_readdir(struct vfs_node *dir, uint32_t index, struct dirent *out)
{
    if (!dir || !(dir->type & VFS_DIR) || !dir->ops || !dir->ops->readdir)
        return -1;
    return dir->ops->readdir(dir, index, out);
}
