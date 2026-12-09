#include <kernel/layout.h>
#include <kernel/multiboot2.h>
#include <kernel/panic.h>
#include <kernel/printk.h>
#include <kernel/spinlock.h>
#include <lib/list.h>
#include <mm/pmm.h>

extern char kernel_end[];

static struct pmm_state pmm;
static uint64_t pmm_bitmap[PMM_BITMAP_MAX_PAGES / 64];
static spinlock_t pmm_lock = SPINLOCK_INIT;

struct pmm_page {
    struct list_head node;
    uint8_t order;
    uint8_t free;
    uint8_t block_head;
    uint32_t ref_count;
};

static struct pmm_page pmm_pages[PMM_BITMAP_MAX_PAGES];
static struct list_head free_area[PMM_MAX_ORDER + 1];

static uint64_t align_down_u64(uint64_t value, uint64_t align)
{
    return value & ~(align - 1);
}

static uint64_t align_up_u64(uint64_t value, uint64_t align)
{
    return (value + align - 1) & ~(align - 1);
}

static enum pmm_region_type mmap_type_to_region(uint32_t type)
{
    switch (type) {
    case MULTIBOOT_MEMORY_AVAILABLE:
        return PMM_REGION_USABLE;
    case MULTIBOOT_MEMORY_ACPI_RECLAIMABLE:
        return PMM_REGION_ACPI_RECLAIMABLE;
    case MULTIBOOT_MEMORY_NVS:
        return PMM_REGION_ACPI_NVS;
    case MULTIBOOT_MEMORY_BADRAM:
        return PMM_REGION_BAD;
    default:
        return PMM_REGION_RESERVED;
    }
}

static int region_has_memory(enum pmm_region_type type)
{
    return type == PMM_REGION_USABLE ||
           type == PMM_REGION_ACPI_RECLAIMABLE ||
           type == PMM_REGION_ACPI_NVS ||
           type == PMM_REGION_BAD;
}

static const char *region_type_name(enum pmm_region_type type)
{
    switch (type) {
    case PMM_REGION_USABLE:
        return "usable";
    case PMM_REGION_ACPI_RECLAIMABLE:
        return "acpi";
    case PMM_REGION_ACPI_NVS:
        return "nvs";
    case PMM_REGION_BAD:
        return "bad";
    default:
        return "reserved";
    }
}

static void add_region(uint64_t base, uint64_t length, enum pmm_region_type type)
{
    uint64_t end;

    if (!length)
        return;
    if (pmm.region_count >= PMM_MAX_REGIONS)
        panic("too many memory regions");

    end = base + length;
    pmm.regions[pmm.region_count].base = base;
    pmm.regions[pmm.region_count].length = length;
    pmm.regions[pmm.region_count].type = type;
    pmm.region_count++;

    if (region_has_memory(type) && end > (pmm.highest_pfn << PAGE_SHIFT))
        pmm.highest_pfn = align_up_u64(end, PAGE_SIZE) >> PAGE_SHIFT;
}

static void recompute_totals(void)
{
    pmm.total_ram_bytes = 0;
    pmm.usable_ram_bytes = 0;
    pmm.reserved_bytes = 0;
    pmm.free_pages = 0;
    for (uint32_t order = 0; order <= PMM_MAX_ORDER; order++)
        pmm.free_area_pages[order] = 0;

    for (uint32_t i = 0; i < pmm.region_count; i++) {
        pmm.total_ram_bytes += pmm.regions[i].length;
        if (pmm.regions[i].type == PMM_REGION_USABLE)
            pmm.usable_ram_bytes += pmm.regions[i].length;
        else
            pmm.reserved_bytes += pmm.regions[i].length;
    }

    for (uint32_t order = 0; order <= PMM_MAX_ORDER; order++) {
        struct list_head *pos;

        list_for_each(pos, &free_area[order]) {
            pmm.free_area_pages[order] += 1ULL << order;
        }

        pmm.free_pages += pmm.free_area_pages[order];
    }
}

static void recompute_free_area_stats(void)
{
    pmm.free_pages = 0;
    for (uint32_t order = 0; order <= PMM_MAX_ORDER; order++) {
        struct list_head *pos;

        pmm.free_area_pages[order] = 0;
        list_for_each(pos, &free_area[order]) {
            pmm.free_area_pages[order] += 1ULL << order;
        }
        pmm.free_pages += pmm.free_area_pages[order];
    }
}

static void bitmap_set(uint64_t pfn)
{
    if (pfn < PMM_BITMAP_MAX_PAGES)
        pmm_bitmap[pfn / 64] |= 1ULL << (pfn % 64);
}

static void bitmap_clear(uint64_t pfn)
{
    if (pfn < PMM_BITMAP_MAX_PAGES)
        pmm_bitmap[pfn / 64] &= ~(1ULL << (pfn % 64));
}

static int bitmap_test(uint64_t pfn)
{
    if (pfn >= PMM_BITMAP_MAX_PAGES)
        return 1;
    return (pmm_bitmap[pfn / 64] & (1ULL << (pfn % 64))) != 0;
}

static void bitmap_mark_range(uint64_t base, uint64_t length, int used)
{
    uint64_t start = align_down_u64(base, PAGE_SIZE) >> PAGE_SHIFT;
    uint64_t end = align_up_u64(base + length, PAGE_SIZE) >> PAGE_SHIFT;

    if (end > PMM_BITMAP_MAX_PAGES)
        end = PMM_BITMAP_MAX_PAGES;

    for (uint64_t pfn = start; pfn < end; pfn++) {
        if (used)
            bitmap_set(pfn);
        else
            bitmap_clear(pfn);
    }
}

static void mark_pages_used(uint64_t pfn, int order)
{
    uint64_t pages = 1ULL << order;

    for (uint64_t i = 0; i < pages; i++) {
        bitmap_set(pfn + i);
        pmm_pages[pfn + i].free = 0;
        pmm_pages[pfn + i].order = 0;
        pmm_pages[pfn + i].block_head = 0;
    }

    pmm_pages[pfn].order = (uint8_t)order;
    pmm_pages[pfn].block_head = 1;
    pmm_pages[pfn].ref_count = 1;
}

static void mark_pages_free(uint64_t pfn, int order)
{
    uint64_t pages = 1ULL << order;

    for (uint64_t i = 0; i < pages; i++) {
        bitmap_clear(pfn + i);
        pmm_pages[pfn + i].free = 0;
        pmm_pages[pfn + i].order = 0;
        pmm_pages[pfn + i].block_head = 0;
    }

    pmm_pages[pfn].free = 1;
    pmm_pages[pfn].order = (uint8_t)order;
    pmm_pages[pfn].block_head = 1;
    pmm_pages[pfn].ref_count = 0;
}

static void buddy_add_block(uint64_t pfn, int order)
{
    if (pfn >= PMM_BITMAP_MAX_PAGES)
        return;

    mark_pages_free(pfn, order);
    list_add_tail(&pmm_pages[pfn].node, &free_area[order]);
}

static void buddy_remove_block(uint64_t pfn)
{
    list_del(&pmm_pages[pfn].node);
    pmm_pages[pfn].free = 0;
}

static void bitmap_init_from_regions(void)
{
    for (uint64_t i = 0; i < PMM_BITMAP_MAX_PAGES / 64; i++)
        pmm_bitmap[i] = ~0ULL;

    for (uint64_t i = 0; i < PMM_BITMAP_MAX_PAGES; i++) {
        list_init(&pmm_pages[i].node);
        pmm_pages[i].order = 0;
        pmm_pages[i].free = 0;
        pmm_pages[i].block_head = 0;
    }

    for (uint32_t i = 0; i < pmm.region_count; i++) {
        if (pmm.regions[i].type == PMM_REGION_USABLE)
            bitmap_mark_range(pmm.regions[i].base, pmm.regions[i].length, 0);
    }
}

static void buddy_seed_range(uint64_t start_pfn, uint64_t end_pfn)
{
    uint64_t pfn = start_pfn;

    if (end_pfn > PMM_BITMAP_MAX_PAGES)
        end_pfn = PMM_BITMAP_MAX_PAGES;

    while (pfn < end_pfn) {
        int order = PMM_MAX_ORDER;

        while (order > 0) {
            uint64_t block_pages = 1ULL << order;

            if ((pfn & (block_pages - 1)) == 0 && pfn + block_pages <= end_pfn)
                break;
            order--;
        }

        buddy_add_block(pfn, order);
        pfn += 1ULL << order;
    }
}

static void buddy_rebuild_from_regions(void)
{
    for (uint32_t order = 0; order <= PMM_MAX_ORDER; order++)
        list_init(&free_area[order]);

    for (uint32_t i = 0; i < pmm.region_count; i++) {
        uint64_t start_pfn;
        uint64_t end_pfn;

        if (pmm.regions[i].type != PMM_REGION_USABLE)
            continue;

        start_pfn = align_up_u64(pmm.regions[i].base, PAGE_SIZE) >> PAGE_SHIFT;
        end_pfn = align_down_u64(pmm.regions[i].base + pmm.regions[i].length,
                                 PAGE_SIZE) >> PAGE_SHIFT;
        buddy_seed_range(start_pfn, end_pfn);
    }
}

static void insert_region(uint32_t index, struct pmm_region region)
{
    if (!region.length)
        return;
    if (pmm.region_count >= PMM_MAX_REGIONS)
        panic("too many memory regions");

    for (uint32_t i = pmm.region_count; i > index; i--)
        pmm.regions[i] = pmm.regions[i - 1];

    pmm.regions[index] = region;
    pmm.region_count++;
}

static void reserve_range(uint64_t base, uint64_t length)
{
    uint64_t reserve_start = align_down_u64(base, PAGE_SIZE);
    uint64_t reserve_end = align_up_u64(base + length, PAGE_SIZE);

    bitmap_mark_range(reserve_start, reserve_end - reserve_start, 1);

    for (uint32_t i = 0; i < pmm.region_count; i++) {
        struct pmm_region *r = &pmm.regions[i];
        uint64_t region_start = r->base;
        uint64_t region_end = r->base + r->length;
        uint64_t overlap_start;
        uint64_t overlap_end;
        struct pmm_region tail;

        if (r->type != PMM_REGION_USABLE)
            continue;
        if (reserve_end <= region_start || reserve_start >= region_end)
            continue;

        overlap_start = reserve_start > region_start ? reserve_start : region_start;
        overlap_end = reserve_end < region_end ? reserve_end : region_end;

        tail.base = overlap_end;
        tail.length = region_end - overlap_end;
        tail.type = PMM_REGION_USABLE;

        r->length = overlap_start - region_start;
        insert_region(i + 1, (struct pmm_region) {
            .base = overlap_start,
            .length = overlap_end - overlap_start,
            .type = PMM_REGION_RESERVED,
        });

        if (tail.length)
            insert_region(i + 2, tail);

        i += 2;
    }
}

static void compact_regions(void)
{
    uint32_t out = 0;

    for (uint32_t i = 0; i < pmm.region_count; i++) {
        if (!pmm.regions[i].length)
            continue;
        pmm.regions[out++] = pmm.regions[i];
    }

    pmm.region_count = out;
}

static void parse_mmap(uintptr_t multiboot_info)
{
    const struct multiboot_tag_mmap *mmap;
    uintptr_t cursor;
    uintptr_t end;

    mmap = (const void *)multiboot_find_tag(multiboot_info, MULTIBOOT_TAG_TYPE_MMAP);
    if (!mmap)
        panic("missing multiboot memory map");

    cursor = (uintptr_t)mmap + sizeof(*mmap);
    end = (uintptr_t)mmap + mmap->size;

    while (cursor + sizeof(struct multiboot_mmap_entry) <= end) {
        const struct multiboot_mmap_entry *entry = (const void *)cursor;
        enum pmm_region_type type = mmap_type_to_region(entry->type);

        add_region(entry->addr, entry->len, type);
        cursor += mmap->entry_size;
    }
}

static void reserve_kernel_image(void)
{
    uint64_t kernel_phys_start = KERNEL_LOAD_PHYS;
    uint64_t kernel_phys_end = (uint64_t)(uintptr_t)kernel_end - KERNEL_BASE;
    uint64_t start = align_down_u64(kernel_phys_start, PAGE_SIZE);
    uint64_t end = align_up_u64(kernel_phys_end, PAGE_SIZE);

    reserve_range(start, end - start);
    printk("pmm: kernel image phys=%p-%p\n",
           (void *)(uintptr_t)start, (void *)(uintptr_t)end);
}

static void reserve_null_page(void)
{
    reserve_range(0, PAGE_SIZE);
}

static void reserve_multiboot_info(uintptr_t multiboot_info)
{
    const struct multiboot_info_header *info = (const void *)multiboot_info;
    uint64_t phys = (uint64_t)multiboot_info - KERNEL_BASE;

    reserve_range(phys, info->total_size);
    printk("pmm: multiboot info phys=%p-%p\n",
           (void *)(uintptr_t)align_down_u64(phys, PAGE_SIZE),
           (void *)(uintptr_t)align_up_u64(phys + info->total_size, PAGE_SIZE));
}

static void reserve_modules(uintptr_t multiboot_info)
{
    const struct multiboot_info_header *info = (const void *)multiboot_info;
    uintptr_t cursor = multiboot_info + sizeof(*info);
    uintptr_t end = multiboot_info + info->total_size;

    while (cursor < end) {
        const struct multiboot_tag *tag = (const void *)cursor;

        if (tag->type == MULTIBOOT_TAG_TYPE_END)
            break;

        if (tag->type == MULTIBOOT_TAG_TYPE_MODULE) {
            const struct multiboot_tag_module *module = (const void *)tag;
            reserve_range(module->mod_start, module->mod_end - module->mod_start);
            printk("pmm: module phys=%p-%p cmd=%s\n",
                   (void *)(uintptr_t)module->mod_start,
                   (void *)(uintptr_t)module->mod_end,
                   module->cmdline);
        }

        cursor += (tag->size + 7) & ~7ULL;
    }
}

void pmm_early_init(uintptr_t multiboot_info)
{
    pmm.region_count = 0;
    pmm.highest_pfn = 0;
    pmm.total_ram_bytes = 0;
    pmm.usable_ram_bytes = 0;
    pmm.reserved_bytes = 0;

    parse_mmap(multiboot_info);
    bitmap_init_from_regions();
    reserve_null_page();
    reserve_kernel_image();
    reserve_multiboot_info(multiboot_info);
    reserve_modules(multiboot_info);
    compact_regions();
    buddy_rebuild_from_regions();
    recompute_totals();
}

const struct pmm_state *pmm_get_state(void)
{
    return &pmm;
}

void pmm_dump_state(void)
{
    recompute_free_area_stats();

    printk("pmm: regions=%u total=%lu KiB usable=%lu KiB highest_pfn=%lu\n",
           pmm.region_count,
           (unsigned long)(pmm.total_ram_bytes / 1024),
           (unsigned long)(pmm.usable_ram_bytes / 1024),
           (unsigned long)pmm.highest_pfn);
    printk("pmm: allocator free_pages=%lu bitmap_limit=%lu MiB\n",
           (unsigned long)pmm.free_pages,
           (unsigned long)((PMM_BITMAP_MAX_PAGES * PAGE_SIZE) / (1024 * 1024)));

    for (uint32_t order = 0; order <= PMM_MAX_ORDER; order++) {
        if (pmm.free_area_pages[order])
            printk("pmm: order=%u free_pages=%lu\n",
                   order, (unsigned long)pmm.free_area_pages[order]);
    }

    for (uint32_t i = 0; i < pmm.region_count; i++) {
        const struct pmm_region *r = &pmm.regions[i];
        printk("pmm: [%u] %s base=%p len=%lu KiB\n",
               i,
               region_type_name(r->type),
               (void *)(uintptr_t)r->base,
               (unsigned long)(r->length / 1024));
    }
}

static int pfn_is_usable(uint64_t pfn)
{
    uint64_t addr = pfn << PAGE_SHIFT;

    for (uint32_t i = 0; i < pmm.region_count; i++) {
        const struct pmm_region *r = &pmm.regions[i];
        if (r->type != PMM_REGION_USABLE)
            continue;
        if (addr >= r->base && addr + PAGE_SIZE <= r->base + r->length)
            return 1;
    }

    return 0;
}

void *pmm_alloc_page(void)
{
    return pmm_alloc_pages(0);
}

void pmm_free_page(void *addr)
{
    pmm_free_pages(addr, 0);
}

static void *pmm_alloc_pages_range(int order, uint64_t min_phys, uint64_t max_phys)
{
    uint64_t min_pfn = align_up_u64(min_phys, PAGE_SIZE) >> PAGE_SHIFT;
    uint64_t max_pfn = max_phys >> PAGE_SHIFT;
    void *ret = NULL;

    if (order < 0 || order > PMM_MAX_ORDER)
        return NULL;

    spinlock_acquire(&pmm_lock);

    for (int current = order; current <= PMM_MAX_ORDER; current++) {
        struct list_head *node;
        struct list_head *tmp;
        uint64_t pfn;

        list_for_each_safe(node, tmp, &free_area[current]) {
            pfn = (uint64_t)(container_of(node, struct pmm_page, node) - pmm_pages);
            if (pfn >= min_pfn && pfn + (1ULL << order) <= max_pfn)
                goto found;
        }

        continue;

found:
        list_del(node);
        pfn = (uint64_t)(container_of(node, struct pmm_page, node) - pmm_pages);
        pmm_pages[pfn].free = 0;

        while (current > order) {
            uint64_t buddy_pfn;

            current--;
            buddy_pfn = pfn + (1ULL << current);
            buddy_add_block(buddy_pfn, current);
        }

        mark_pages_used(pfn, order);
        if (pmm.free_pages >= (1ULL << order))
            pmm.free_pages -= 1ULL << order;
        ret = (void *)(uintptr_t)(pfn << PAGE_SHIFT);
        break;
    }

    spinlock_release(&pmm_lock);
    return ret;
}

void *pmm_alloc_pages(int order)
{
    return pmm_alloc_pages_range(order, 0, ~0ULL);
}

void *pmm_alloc_pages_below(int order, uint64_t max_phys)
{
    return pmm_alloc_pages_range(order, 0, max_phys);
}

void *pmm_alloc_pages_between(int order, uint64_t min_phys, uint64_t max_phys)
{
    return pmm_alloc_pages_range(order, min_phys, max_phys);
}

void pmm_free_pages(void *addr, int order)
{
    uint64_t pfn = (uint64_t)(uintptr_t)addr >> PAGE_SHIFT;
    uint64_t freed_pages;

    if (order < 0 || order > PMM_MAX_ORDER)
        return;
    if (pfn >= PMM_BITMAP_MAX_PAGES || (pfn & ((1ULL << order) - 1)))
        return;

    spinlock_acquire(&pmm_lock);

    if (!pmm_pages[pfn].block_head || pmm_pages[pfn].free ||
        pmm_pages[pfn].order != order)
        goto out;

    if (pmm_pages[pfn].ref_count > 1) {
        pmm_pages[pfn].ref_count--;
        goto out;
    }
    pmm_pages[pfn].ref_count = 0;

    freed_pages = 1ULL << order;

    for (uint64_t i = 0; i < (1ULL << order); i++) {
        if (!pfn_is_usable(pfn + i) || !bitmap_test(pfn + i))
            goto out;
    }

    mark_pages_free(pfn, order);

    while (order < PMM_MAX_ORDER) {
        uint64_t buddy_pfn = pfn ^ (1ULL << order);

        if (buddy_pfn >= PMM_BITMAP_MAX_PAGES)
            break;
        if (!pmm_pages[buddy_pfn].free || pmm_pages[buddy_pfn].order != order)
            break;

        buddy_remove_block(buddy_pfn);
        if (buddy_pfn < pfn)
            pfn = buddy_pfn;
        order++;
        mark_pages_free(pfn, order);
    }

    buddy_add_block(pfn, order);
    pmm.free_pages += freed_pages;

out:
    spinlock_release(&pmm_lock);
}
void pmm_page_ref(void *addr)
{
    uint64_t pfn = (uint64_t)(uintptr_t)addr >> PAGE_SHIFT;
    if (pfn >= PMM_BITMAP_MAX_PAGES) return;
    
    spinlock_acquire(&pmm_lock);
    pmm_pages[pfn].ref_count++;
    spinlock_release(&pmm_lock);
}

void pmm_page_unref(void *addr)
{
    pmm_free_page(addr);
}

uint32_t pmm_page_get_ref(void *addr)
{
    uint64_t pfn = (uint64_t)(uintptr_t)addr >> PAGE_SHIFT;
    if (pfn >= PMM_BITMAP_MAX_PAGES) return 0;
    return pmm_pages[pfn].ref_count;
}

void pmm_reserve(uint64_t base, uint64_t length)
{
    uint64_t start = align_down_u64(base, PAGE_SIZE);
    uint64_t end = align_up_u64(base + length, PAGE_SIZE);

    spinlock_acquire(&pmm_lock);
    for (uint64_t addr = start; addr < end; addr += PAGE_SIZE) {
        uint64_t pfn = addr >> PAGE_SHIFT;
        if (pfn < PMM_BITMAP_MAX_PAGES) {
            bitmap_set(pfn);
            pmm_pages[pfn].free = 0;
        }
    }
    spinlock_release(&pmm_lock);
}
