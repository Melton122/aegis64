#ifndef AEGIS64_KERNEL_MUTEX_H
#define AEGIS64_KERNEL_MUTEX_H

#include <kernel/spinlock.h>
#include <lib/list.h>

struct mutex {
    spinlock_t lock;
    int locked;
    struct list_head wait_queue;
    struct thread *owner;
};

void mutex_init(struct mutex *m);
void mutex_acquire(struct mutex *m);
void mutex_release(struct mutex *m);

#endif
