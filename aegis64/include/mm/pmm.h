#ifndef AEGIS64_MM_PMM_H
#define AEGIS64_MM_PMM_H

#include <kernel/types.h>

#define PMM_MAX_REGIONS 64
#define PMM_BITMAP_MAX_PAGES (4ULL * 1024ULL * 1024ULL)
#define MAX_ORDER 10
#define PMM_MAX_ORDER MAX_ORDER

enum pmm_region_type {
    PMM_REGION_USABLE,
    PMM_REGION_RESERVED,
    PMM_REGION_ACPI_RECLAIMABLE,
    PMM_REGION_ACPI_NVS,
    PMM_REGION_BAD,
};

struct pmm_region {
    uint64_t base;
    uint64_t length;
    enum pmm_region_type type;
};

struct pmm_state {
    struct pmm_region regions[PMM_MAX_REGIONS];
    uint32_t region_count;
    uint64_t highest_pfn;
    uint64_t total_ram_bytes;
    uint64_t usable_ram_bytes;
    uint64_t reserved_bytes;
    uint64_t free_pages;
    uint64_t free_area_pages[PMM_MAX_ORDER + 1];
};

void pmm_early_init(uintptr_t multiboot_info);
const struct pmm_state *pmm_get_state(void);
void pmm_dump_state(void);
void *pmm_alloc_pages(int order);
void *pmm_alloc_pages_below(int order, uint64_t max_phys);
void *pmm_alloc_pages_between(int order, uint64_t min_phys, uint64_t max_phys);
void pmm_free_pages(void *addr, int order);
void *pmm_alloc_page(void);
void pmm_free_page(void *addr);

void pmm_page_ref(void *addr);
void pmm_page_unref(void *addr);
uint32_t pmm_page_get_ref(void *addr);

/* Reserve a physical address range (mark as used in PMM) */
void pmm_reserve(uint64_t base, uint64_t length);

#endif
