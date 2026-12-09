#ifndef AEGIS64_KERNEL_SPINLOCK_H
#define AEGIS64_KERNEL_SPINLOCK_H

#include <kernel/types.h>
#include <kernel/atomic.h>

/* Basic spinlock using test-and-set */
typedef struct {
    volatile uint32_t locked;
} spinlock_t;

#define SPINLOCK_INIT {0}

static inline void spinlock_init(spinlock_t *lock)
{
    lock->locked = 0;
}

static inline void spinlock_acquire(spinlock_t *lock)
{
    while (__sync_lock_test_and_set(&lock->locked, 1)) {
        while (lock->locked) {
            __asm__ volatile ("pause" ::: "memory");
        }
    }
}

static inline void spinlock_release(spinlock_t *lock)
{
    __sync_lock_release(&lock->locked);
}

/* IRQ-safe spinlock: saves and disables interrupts, restores on release */
typedef struct {
    volatile uint32_t locked;
    uint32_t flags;
} spinlock_irq_t;

#define SPINLOCK_IRQ_INIT {0, 0}

static inline void spinlock_irq_init(spinlock_irq_t *lock)
{
    lock->locked = 0;
    lock->flags = 0;
}

static inline void spinlock_irq_acquire(spinlock_irq_t *lock)
{
    uint64_t rflags;
    __asm__ volatile (
        "pushfq\n"
        "pop %0\n"
        "cli"
        : "=rm"(rflags) : : "memory"
    );
    lock->flags = (uint32_t)rflags;

    while (__sync_lock_test_and_set(&lock->locked, 1)) {
        while (lock->locked) {
            __asm__ volatile ("pause" ::: "memory");
        }
    }
}

static inline void spinlock_irq_release(spinlock_irq_t *lock)
{
    __sync_lock_release(&lock->locked);
    __asm__ volatile (
        "push %0\n"
        "popfq"
        : : "rm"((uint64_t)lock->flags) : "memory"
    );
}

/* Ticket lock: fair, FIFO-ordered spinlock */
typedef struct {
    volatile uint32_t next_ticket;
    volatile uint32_t now_serving;
} ticket_lock_t;

#define TICKET_LOCK_INIT {0, 0}

static inline void ticket_lock_init(ticket_lock_t *lock)
{
    lock->next_ticket = 0;
    lock->now_serving = 0;
}

static inline void ticket_lock_acquire(ticket_lock_t *lock)
{
    uint32_t ticket = atomic_fetch_add32(&lock->next_ticket, 1);
    while (atomic_load((volatile uint64_t *)&lock->now_serving) != ticket) {
        __asm__ volatile ("pause" ::: "memory");
    }
}

static inline void ticket_lock_release(ticket_lock_t *lock)
{
    atomic_add((volatile uint64_t *)&lock->now_serving, 1);
}

#endif
