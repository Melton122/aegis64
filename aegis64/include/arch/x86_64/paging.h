#ifndef AEGIS64_ARCH_X86_64_PAGING_H
#define AEGIS64_ARCH_X86_64_PAGING_H

#include <kernel/types.h>

typedef uint64_t pte_t;
typedef uint64_t pde_t;
typedef uint64_t pdpte_t;
typedef uint64_t pml4e_t;

#define PTE_PRESENT        (1ULL << 0)
#define PTE_WRITABLE       (1ULL << 1)
#define PTE_USER           (1ULL << 2)
#define PTE_WRITETHROUGH   (1ULL << 3)
#define PTE_NOCACHE        (1ULL << 4)
#define PTE_ACCESSED       (1ULL << 5)
#define PTE_DIRTY          (1ULL << 6)
#define PTE_HUGE           (1ULL << 7)
#define PTE_GLOBAL         (1ULL << 8)
#define PTE_NX             (1ULL << 63)

#define PTE_ADDR_MASK      0x000FFFFFFFFFF000ULL

static inline uint16_t pml4_index(uint64_t addr)
{
    return (addr >> 39) & 0x1FF;
}

static inline uint16_t pdpt_index(uint64_t addr)
{
    return (addr >> 30) & 0x1FF;
}

static inline uint16_t pd_index(uint64_t addr)
{
    return (addr >> 21) & 0x1FF;
}

static inline uint16_t pt_index(uint64_t addr)
{
    return (addr >> 12) & 0x1FF;
}

static inline void tlb_flush_single(uint64_t addr)
{
    __asm__ volatile ("invlpg (%0)" : : "r"(addr) : "memory");
}

static inline void tlb_flush_all(void)
{
    uint64_t val;
    __asm__ volatile ("mov %%cr3, %0; mov %0, %%cr3" : "=r"(val) : : "memory");
}

#endif
