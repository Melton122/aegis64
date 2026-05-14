#include <kernel/panic.h>
#include <kernel/printk.h>
#include <kernel/spinlock.h>
#include <sched/sched.h>
#include <sched/thread.h>
#include <time/timer.h>

extern void context_switch(struct thread_context *old, struct thread_context *new);
extern void thread_set_current(struct thread *t);

static struct list_head ready_list = LIST_HEAD_INIT(ready_list);
static struct list_head sleeping_list = LIST_HEAD_INIT(sleeping_list);
static spinlock_t sched_lock = SPINLOCK_INIT;

void sched_init(void)
{
    printk("sched: round-robin list-based scheduler initialized\n");
}

void sched_add(struct thread *t)
{
    spinlock_acquire(&sched_lock);
    if (t->state == THREAD_READY) {
        list_add_tail(&t->node, &ready_list);
    } else if (t->state == THREAD_SLEEPING) {
        list_add_tail(&t->node, &sleeping_list);
    }
    spinlock_release(&sched_lock);
}

void sched_remove(struct thread *t)
{
    spinlock_acquire(&sched_lock);
    list_del(&t->node);
    spinlock_release(&sched_lock);
}

static void wake_sleeping_threads(void)
{
    uint64_t now = timer_ticks();
    struct thread *t, *tmp;
    
    list_for_each_entry_safe(t, tmp, &sleeping_list, node) {
        if (now >= t->sleep_until) {
            t->state = THREAD_READY;
            list_del(&t->node);
            list_add_tail(&t->node, &ready_list);
        }
    }
}

void sched_schedule(void)
{
    spinlock_acquire(&sched_lock);

    wake_sleeping_threads();

    struct thread *prev = thread_current();
    struct thread *next = NULL;

    if (!list_empty(&ready_list)) {
        next = list_first_entry(&ready_list, struct thread, node);
        printk("DEBUG sched: switching from %s to %s\n", prev->name, next->name);
        list_del(&next->node);
    }

    if (!next) {
        /* If nothing is ready, and current is running/ready, keep running it.
           Actually, we should always have an idle thread. */
        if (prev->state == THREAD_RUNNING) {
            spinlock_release(&sched_lock);
            return;
        }
        panic("sched: nothing to run");
    }

    if (prev->state == THREAD_RUNNING) {
        prev->state = THREAD_READY;
        list_add_tail(&prev->node, &ready_list);
    }

    next->state = THREAD_RUNNING;
    thread_set_current(next);

    /* Only switch if actually changing threads */
    if (prev != next) {
        spinlock_release(&sched_lock);
        context_switch(&prev->ctx, &next->ctx);
    } else {
        spinlock_release(&sched_lock);
    }
}

void sched_tick(void)
{
    sched_schedule();
}
