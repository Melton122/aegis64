#include <kernel/panic.h>
#include <kernel/printk.h>
#include <kernel/spinlock.h>
#include <arch/x86_64/apic.h>
#include <sched/sched.h>
#include <sched/thread.h>
#include <time/timer.h>

extern void context_switch(struct thread_context *old, struct thread_context *new);
extern void thread_set_current(struct thread *t);

#define MAX_CPUS 32

/* Per-CPU scheduler state */
struct percpu_sched {
    struct list_head ready_list;
    struct list_head sleeping_list;
    spinlock_t lock;
    struct thread *idle;
    uint64_t switch_count;
} __attribute__((aligned(64)));

static struct percpu_sched percpu[MAX_CPUS];
static int sched_ready = 0;

/* Find per-CPU state by APIC ID */
static struct percpu_sched *get_local_sched(void)
{
    uint8_t id = apic_get_id();
    if (id >= MAX_CPUS) id = 0;
    return &percpu[id];
}

void sched_init(void)
{
    for (int i = 0; i < MAX_CPUS; i++) {
        list_init(&percpu[i].ready_list);
        list_init(&percpu[i].sleeping_list);
        spinlock_init(&percpu[i].lock);
        percpu[i].idle = NULL;
        percpu[i].switch_count = 0;
    }
    sched_ready = 1;
    printk("sched: per-core scheduler initialized (%d CPU slots)\n", MAX_CPUS);
}

void sched_add(struct thread *t)
{
    struct percpu_sched *local = get_local_sched();

    /* Assign to the CPU with the shortest ready queue */
    int min_len = 999999;
    struct percpu_sched *target = local;

    for (int i = 0; i < MAX_CPUS && sched_ready; i++) {
        if (!list_empty(&percpu[i].ready_list)) {
            int len = 0;
            struct thread *pos;
            list_for_each_entry(pos, &percpu[i].ready_list, node) len++;
            if (len < min_len) {
                min_len = len;
                target = &percpu[i];
            }
        }
    }

    spinlock_acquire(&target->lock);
    if (t->state == THREAD_READY) {
        list_add_tail(&t->node, &target->ready_list);
    } else if (t->state == THREAD_SLEEPING) {
        list_add_tail(&t->node, &target->sleeping_list);
    }
    spinlock_release(&target->lock);
}

void sched_remove(struct thread *t)
{
    /* Remove from whichever list it's on */
    for (int i = 0; i < MAX_CPUS; i++) {
        spinlock_acquire(&percpu[i].lock);
        if (t->node.next != &t->node) { /* Is on a list */
            list_del(&t->node);
            spinlock_release(&percpu[i].lock);
            return;
        }
        spinlock_release(&percpu[i].lock);
    }
}

static void wake_sleeping_threads(struct percpu_sched *local)
{
    uint64_t now = timer_ticks();
    struct thread *t, *tmp;

    list_for_each_entry_safe(t, tmp, &local->sleeping_list, node) {
        if (now >= t->sleep_until) {
            t->state = THREAD_READY;
            list_del(&t->node);
            list_add_tail(&t->node, &local->ready_list);
        }
    }
}

/* Steal a thread from a busier CPU */
static struct thread *steal_thread(void)
{
    uint8_t my_id = apic_get_id();
    int my_len = 0;
    struct thread *pos;
    list_for_each_entry(pos, &percpu[my_id].ready_list, node) my_len++;

    for (int i = 0; i < MAX_CPUS; i++) {
        if (i == my_id) continue;

        spinlock_acquire(&percpu[i].lock);
        int len = 0;
        list_for_each_entry(pos, &percpu[i].ready_list, node) len++;

        if (len > my_len + 1) {
            /* Steal from the busiest CPU */
            if (!list_empty(&percpu[i].ready_list)) {
                struct thread *victim = list_first_entry(&percpu[i].ready_list, struct thread, node);
                list_del(&victim->node);
                spinlock_release(&percpu[i].lock);

                /* Move to our ready list */
                struct percpu_sched *local = get_local_sched();
                spinlock_acquire(&local->lock);
                list_add_tail(&victim->node, &local->ready_list);
                spinlock_release(&local->lock);
                return victim;
            }
        }
        spinlock_release(&percpu[i].lock);
    }
    return NULL;
}

void sched_schedule(void)
{
    struct percpu_sched *local = get_local_sched();

    spinlock_acquire(&local->lock);

    wake_sleeping_threads(local);

    struct thread *prev = thread_current();
    struct thread *next = NULL;

    if (!list_empty(&local->ready_list)) {
        next = list_first_entry(&local->ready_list, struct thread, node);
        list_del(&next->node);
    }

    /* If local queue is empty, try to steal */
    if (!next) {
        spinlock_release(&local->lock);
        next = steal_thread();
        spinlock_acquire(&local->lock);
    }

    if (!next) {
        if (prev->state == THREAD_RUNNING) {
            spinlock_release(&local->lock);
            return;
        }
        panic("sched: nothing to run");
    }

    if (prev->state == THREAD_RUNNING) {
        prev->state = THREAD_READY;
        list_add_tail(&prev->node, &local->ready_list);
    }

    next->state = THREAD_RUNNING;
    thread_set_current(next);
    local->switch_count++;

    if (prev != next) {
        spinlock_release(&local->lock);
        context_switch(&prev->ctx, &next->ctx);
    } else {
        spinlock_release(&local->lock);
    }
}

void sched_tick(void)
{
    sched_schedule();
}
