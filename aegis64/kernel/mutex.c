#include <kernel/mutex.h>
#include <sched/thread.h>
#include <sched/sched.h>

void mutex_init(struct mutex *m)
{
    spinlock_init(&m->lock);
    m->locked = 0;
    list_init(&m->wait_queue);
    m->owner = NULL;
}

void mutex_acquire(struct mutex *m)
{
    spinlock_acquire(&m->lock);
    
    while (m->locked) {
        struct thread *current = thread_current();
        /* Add to wait queue and block */
        list_add_tail(&current->wait_node, &m->wait_queue);
        
        spinlock_release(&m->lock);
        thread_block();
        spinlock_acquire(&m->lock);
    }
    
    m->locked = 1;
    m->owner = thread_current();
    spinlock_release(&m->lock);
}

void mutex_release(struct mutex *m)
{
    spinlock_acquire(&m->lock);
    
    m->locked = 0;
    m->owner = NULL;
    
    /* Wake up one waiter */
    if (!list_empty(&m->wait_queue)) {
        struct thread *t = list_first_entry(&m->wait_queue, struct thread, wait_node);
        list_del(&t->wait_node);
        thread_unblock(t);
    }
    
    spinlock_release(&m->lock);
}
