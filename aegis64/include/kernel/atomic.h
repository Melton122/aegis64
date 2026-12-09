#ifndef AEGIS64_KERNEL_ATOMIC_H
#define AEGIS64_KERNEL_ATOMIC_H

#include <kernel/types.h>

/* Atomic compare-and-swap: if *ptr == old, set *ptr = new. Returns old value. */
static inline uint64_t atomic_cmpxchg(volatile uint64_t *ptr, uint64_t old_val, uint64_t new_val)
{
    __sync_bool_compare_and_swap(ptr, old_val, new_val);
    return old_val;
}

/* Atomic exchange: set *ptr = val, return old value */
static inline uint64_t atomic_exchange(volatile uint64_t *ptr, uint64_t val)
{
    uint64_t old;
    do {
        old = *ptr;
    } while (__sync_val_compare_and_swap(ptr, old, val) != old);
    return old;
}

/* Atomic fetch-and-add */
static inline uint64_t atomic_fetch_add(volatile uint64_t *ptr, uint64_t val)
{
    return __sync_fetch_and_add(ptr, val);
}

/* Atomic fetch-and-sub */
static inline uint64_t atomic_fetch_sub(volatile uint64_t *ptr, uint64_t val)
{
    return __sync_fetch_and_sub(ptr, val);
}

/* Atomic add (no return value) */
static inline void atomic_add(volatile uint64_t *ptr, uint64_t val)
{
    __sync_fetch_and_add(ptr, val);
}

/* Atomic subtract */
static inline void atomic_sub(volatile uint64_t *ptr, uint64_t val)
{
    __sync_fetch_and_sub(ptr, val);
}

/* Atomic load */
static inline uint64_t atomic_load(volatile uint64_t *ptr)
{
    return __atomic_load_n(ptr, __ATOMIC_SEQ_CST);
}

/* Atomic store */
static inline void atomic_store(volatile uint64_t *ptr, uint64_t val)
{
    __atomic_store_n(ptr, val, __ATOMIC_SEQ_CST);
}

/* Full memory barrier */
static inline void mb(void)
{
    __sync_synchronize();
}

/* Read memory barrier */
static inline void rmb(void)
{
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
}

/* Write memory barrier */
static inline void wmb(void)
{
    __atomic_thread_fence(__ATOMIC_RELEASE);
}

/* 32-bit atomic operations */
static inline uint32_t atomic_cmpxchg32(volatile uint32_t *ptr, uint32_t old_val, uint32_t new_val)
{
    __sync_bool_compare_and_swap(ptr, old_val, new_val);
    return old_val;
}

static inline uint32_t atomic_fetch_add32(volatile uint32_t *ptr, uint32_t val)
{
    return __sync_fetch_and_add(ptr, val);
}

/* Test-and-set (returns old value) */
static inline int test_and_set(volatile int *ptr)
{
    return __sync_lock_test_and_set(ptr, 1);
}

/* Clear */
static inline void atomic_clear(volatile int *ptr)
{
    __sync_lock_release(ptr);
}

#endif
