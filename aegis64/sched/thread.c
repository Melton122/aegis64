#include <kernel/layout.h>
#include <kernel/panic.h>
#include <kernel/printk.h>
#include <lib/string.h>
#include <mm/pmm.h>
#include <mm/slab.h>
#include <kernel/process.h>
#include <sched/thread.h>
#include <sched/sched.h>
#include <arch/x86_64/apic.h>
#include <arch/x86_64/tss.h>

extern void context_switch(struct thread_context *old, struct thread_context *new);

#define MAX_CPUS 32
static struct kmem_cache *thread_cache;
static uint32_t next_tid = 1;
static struct thread *percpu_current[MAX_CPUS];

static struct thread *get_current(void)
{
    uint8_t id = apic_get_id();
    if (id >= MAX_CPUS) id = 0;
    return percpu_current[id];
}

static void set_current(struct thread *t)
{
    uint8_t id = apic_get_id();
    if (id >= MAX_CPUS) id = 0;
    percpu_current[id] = t;
}

static void thread_trampoline(void)
{
    struct thread *cur = get_current();
    thread_func_t func = (thread_func_t)(uintptr_t)cur->ctx.r12;
    void *arg = (void *)(uintptr_t)cur->ctx.r13;
    func(arg);
    thread_exit();
}

static void create_idle_thread(int cpu_id)
{
    struct thread *t = kmem_cache_alloc(thread_cache);
    memset(t, 0, sizeof(*t));
    t->tid = 0;
    strcpy(t->name, "idle");
    t->state = THREAD_RUNNING;
    list_init(&t->node);
    list_init(&t->wait_node);
    percpu_current[cpu_id] = t;
}

void thread_init(void)
{
    thread_cache = kmem_cache_create("thread", sizeof(struct thread), __alignof__(struct thread));
    if (!thread_cache) panic("thread: failed to create cache");

    create_idle_thread(0); /* BSP */
    printk("thread: initialized, idle tid=0\n");
}

void thread_init_ap(void)
{
    uint8_t id = apic_get_id();
    create_idle_thread(id);
}

struct thread *thread_create(const char *name, thread_func_t func, void *arg)
{
    struct thread *t = kmem_cache_alloc(thread_cache);
    if (!t) return NULL;

    memset(t, 0, sizeof(*t));
    t->tid = next_tid++;
    strncpy(t->name, name, THREAD_NAME_MAX - 1);
    list_init(&t->node);
    list_init(&t->wait_node);

    void *stack_phys = pmm_alloc_pages(2);
    t->kernel_stack_phys = (uint64_t)(uintptr_t)stack_phys;
    t->kernel_stack = (void *)(PHYS_DIRECT_MAP_BASE + t->kernel_stack_phys);

    uint64_t stack_top = (uint64_t)(uintptr_t)t->kernel_stack + THREAD_STACK_SIZE;
    stack_top &= ~0xFULL;
    stack_top -= 8;
    *(uint64_t *)stack_top = 0;

    t->ctx.rsp = stack_top;
    t->ctx.rip = (uint64_t)(uintptr_t)thread_trampoline;
    t->ctx.rflags = 0x202; /* IF bit set */
    t->ctx.r12 = (uint64_t)(uintptr_t)func;
    t->ctx.r13 = (uint64_t)(uintptr_t)arg;

    t->state = THREAD_READY;
    sched_add(t);

    return t;
}

struct thread *thread_current(void) { return get_current(); }

void thread_exit(void)
{
    struct thread *cur = get_current();
    cur->state = THREAD_DEAD;
    if (cur->process) cur->process->state = PROC_ZOMBIE;
    sched_schedule();
    panic("thread_exit: returned");
}

void thread_yield(void) { sched_schedule(); }

void thread_sleep(uint64_t ticks)
{
    extern uint64_t timer_ticks(void);
    struct thread *cur = get_current();
    cur->sleep_until = timer_ticks() + ticks;
    cur->state = THREAD_SLEEPING;
    sched_schedule();
}

void thread_block(void)
{
    struct thread *cur = get_current();
    cur->state = THREAD_SLEEPING;
    sched_schedule();
}

void thread_unblock(struct thread *t)
{
    t->state = THREAD_READY;
    sched_add(t);
}

void thread_set_current(struct thread *t)
{
    set_current(t);
    if (t->kernel_stack) {
        tss_set_rsp0((uintptr_t)t->kernel_stack + THREAD_STACK_SIZE);
    }
}
