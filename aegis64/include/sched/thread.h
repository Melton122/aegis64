#ifndef AEGIS64_SCHED_THREAD_H
#define AEGIS64_SCHED_THREAD_H

#include <kernel/types.h>
#include <lib/list.h>

#define THREAD_STACK_SIZE (PAGE_SIZE * 4)
#define THREAD_NAME_MAX  32

enum thread_state {
    THREAD_READY,
    THREAD_RUNNING,
    THREAD_SLEEPING,
    THREAD_DEAD,
};

/*
 * CPU context saved/restored during a context switch.
 * Only callee-saved registers are needed because the switch happens
 * inside a C function call (the ABI guarantees caller-saved regs are
 * already on the stack).
 */
struct thread_context {
    uint64_t rbx;
    uint64_t rbp;
    uint64_t r12;
    uint64_t r13;
    uint64_t r14;
    uint64_t r15;
    uint64_t rsp;
    uint64_t rip;
    uint64_t rflags;
} __attribute__((packed));

struct process;

struct thread {
    uint32_t tid;
    char name[THREAD_NAME_MAX];
    enum thread_state state;
    struct thread_context ctx;
    void *kernel_stack;
    uint64_t kernel_stack_phys;
    struct list_head node;
    struct list_head wait_node;
    uint64_t sleep_until;
    struct process *process;
};

typedef void (*thread_func_t)(void *arg);

void thread_init(void);
void thread_init_ap(void);
struct thread *thread_create(const char *name, thread_func_t func, void *arg);
struct thread *thread_current(void);
void thread_exit(void);
void thread_yield(void);
void thread_sleep(uint64_t ticks);
void thread_block(void);
void thread_unblock(struct thread *t);

#endif
