#include <fs/vfs.h>
#include <kernel/spinlock.h>
#include <mm/slab.h>
#include <lib/string.h>

#define PIPE_BUF_SIZE 4096

struct pipe {
    spinlock_t lock;
    uint8_t buffer[PIPE_BUF_SIZE];
    uint32_t head, tail;
};

static int pipe_read(struct vfs_node *node, uint64_t offset, uint64_t size, void *buf)
{
    struct pipe *p = node->private;
    size_t i = 0;
    (void)offset;
    
    spinlock_acquire(&p->lock);
    while (i < size && p->head != p->tail) {
        ((uint8_t *)buf)[i++] = p->buffer[p->tail % PIPE_BUF_SIZE];
        p->tail++;
    }
    spinlock_release(&p->lock);
    return i;
}

static int pipe_write(struct vfs_node *node, uint64_t offset, uint64_t size, const void *buf)
{
    struct pipe *p = node->private;
    size_t i = 0;
    (void)offset;
    
    spinlock_acquire(&p->lock);
    while (i < size) {
        p->buffer[p->head % PIPE_BUF_SIZE] = ((uint8_t *)buf)[i++];
        p->head++;
    }
    spinlock_release(&p->lock);
    return i;
}

static struct vfs_ops pipe_ops = {
    .read = pipe_read,
    .write = pipe_write,
};

int vfs_pipe(struct vfs_node **master, struct vfs_node **slave)
{
    struct pipe *p = kmalloc(sizeof(struct pipe));
    memset(p, 0, sizeof(*p));
    spinlock_init(&p->lock);
    
    *master = kmalloc(sizeof(struct vfs_node));
    *slave = kmalloc(sizeof(struct vfs_node));
    
    memset(*master, 0, sizeof(struct vfs_node));
    memset(*slave, 0, sizeof(struct vfs_node));
    
    strcpy((*master)->name, "pipe_master");
    (*master)->ops = &pipe_ops;
    (*master)->private = p;
    
    strcpy((*slave)->name, "pipe_slave");
    (*slave)->ops = &pipe_ops;
    (*slave)->private = p;
    
    return 0;
}
