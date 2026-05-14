#include <kernel/pty.h>
#include <kernel/spinlock.h>
#include <mm/slab.h>
#include <lib/string.h>
#include <kernel/printk.h>

#define PTY_BUF_SIZE 4096

struct pty {
    spinlock_t lock;
    uint8_t master_buf[PTY_BUF_SIZE];
    uint32_t master_head, master_tail;
    uint8_t slave_buf[PTY_BUF_SIZE];
    uint32_t slave_head, slave_tail;
};

static struct pty pty0;

int pty_master_write(const void *buf, size_t count)
{
    struct pty *p = &pty0;
    size_t i = 0;

    spinlock_acquire(&p->lock);
    while (i < count) {
        p->master_buf[p->master_head % PTY_BUF_SIZE] = ((const uint8_t *)buf)[i++];
        p->master_head++;
    }
    spinlock_release(&p->lock);
    return i;
}

int pty_slave_read(void *buf, size_t count)
{
    struct pty *p = &pty0;
    size_t i = 0;

    spinlock_acquire(&p->lock);
    while (i < count && p->master_head != p->master_tail) {
        ((uint8_t *)buf)[i++] = p->master_buf[p->master_tail % PTY_BUF_SIZE];
        p->master_tail++;
    }
    spinlock_release(&p->lock);
    return i;
}

int pty_slave_write(const void *buf, size_t count)
{
    struct pty *p = &pty0;
    size_t i = 0;

    spinlock_acquire(&p->lock);
    while (i < count) {
        p->slave_buf[p->slave_head % PTY_BUF_SIZE] = ((const uint8_t *)buf)[i++];
        p->slave_head++;
    }
    spinlock_release(&p->lock);
    return i;
}

int pty_master_read(void *buf, size_t count)
{
    struct pty *p = &pty0;
    size_t i = 0;

    spinlock_acquire(&p->lock);
    while (i < count && p->slave_head != p->slave_tail) {
        ((uint8_t *)buf)[i++] = p->slave_buf[p->slave_tail % PTY_BUF_SIZE];
        p->slave_tail++;
    }
    spinlock_release(&p->lock);
    return i;
}

void pty_init(void)
{
    memset(&pty0, 0, sizeof(pty0));
    spinlock_init(&pty0.lock);
    printk("pty: pseudo-terminal subsystem initialized\n");
}
