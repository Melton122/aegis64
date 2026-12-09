#include <arch/x86_64/paging.h>
#include <kernel/layout.h>
#include <kernel/panic.h>
#include <kernel/printk.h>
#include <kernel/process.h>
#include <kernel/spinlock.h>
#include <lib/string.h>
#include <mm/pmm.h>
#include <mm/slab.h>
#include <mm/swap.h>
#include <mm/vmm.h>

static struct page_table *kernel_pml4;
static struct page_table bootstrap_tables[32];
static size_t bootstrap_table_next;
static int vmm_ready = 0;
static spinlock_t vmm_lock = SPINLOCK_INIT;

void vmm_load_cr3(uint64_t phys)
{
    __asm__ volatile ("mov %0, %%cr3" : : "r"(phys) : "memory");
}

uint64_t vmm_read_cr3(void)
{
    uint64_t value;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(value));
    return value;
}

uintptr_t phys_to_virt(uint64_t phys)
{
    return (uintptr_t)(PHYS_DIRECT_MAP_BASE + phys);
}

static void *phys_to_ptr(uint64_t phys)
{
    return (void *)phys_to_virt(phys);
}

uint64_t virt_to_phys(uintptr_t virt)
{
    if (virt >= PHYS_DIRECT_MAP_BASE)
        return virt - PHYS_DIRECT_MAP_BASE;
    if (virt >= KERNEL_BASE)
        return virt - KERNEL_BASE;
    return virt;
}

static void *early_phys_to_virt(uint64_t phys)
{
    if (phys >= 0x40000000ULL)
        panic("early page table page above boot map");
    return (void *)(uintptr_t)(KERNEL_BASE + phys);
}

static struct page_table *alloc_table(void)
{
    struct page_table *table;

    if (bootstrap_table_next >= sizeof(bootstrap_tables) / sizeof(bootstrap_tables[0]))
        panic("out of bootstrap page tables");

    table = &bootstrap_tables[bootstrap_table_next++];
    memset(table, 0, sizeof(*table));

    return table;
}

static struct page_table *entry_table(uint64_t entry)
{
    uint64_t phys = entry & PTE_ADDR_MASK;
    if (vmm_ready)
        return (struct page_table *)phys_to_virt(phys);
    return early_phys_to_virt(phys);
}

static struct page_table *ensure_next_table(struct page_table *table,
                                            uint16_t index,
                                            uint64_t flags)
{
    uint64_t entry = table->entries[index];
    struct page_table *next;

    if (entry & PTE_PRESENT)
        return entry_table(entry);

    if (vmm_ready) {
        void *p = pmm_alloc_page();
        if (!p) return NULL;
        next = (struct page_table *)phys_to_virt((uintptr_t)p);
    } else {
        next = alloc_table();
    }
    
    memset(next, 0, PAGE_SIZE);
    table->entries[index] = virt_to_phys((uintptr_t)next) |
                            PTE_PRESENT | PTE_WRITABLE | (flags & PTE_USER);
    return next;
}

int vmm_map_page(uint64_t virt, uint64_t phys, uint64_t flags)
{
    struct page_table *pdpt;
    struct page_table *pd;
    struct page_table *pt;

    if ((virt & (PAGE_SIZE - 1)) || (phys & (PAGE_SIZE - 1)))
        return -1;

    spinlock_acquire(&vmm_lock);
    pdpt = ensure_next_table(kernel_pml4, pml4_index(virt), flags);
    pd = ensure_next_table(pdpt, pdpt_index(virt), flags);
    pt = ensure_next_table(pd, pd_index(virt), flags);
    pt->entries[pt_index(virt)] = phys | flags | PTE_PRESENT;
    spinlock_release(&vmm_lock);
    return 0;
}

int vmm_map_huge_2m(uint64_t virt, uint64_t phys, uint64_t flags)
{
    struct page_table *pdpt;
    struct page_table *pd;

    if ((virt & (HUGE_PAGE_SIZE - 1)) || (phys & (HUGE_PAGE_SIZE - 1)))
        return -1;

    spinlock_acquire(&vmm_lock);
    pdpt = ensure_next_table(kernel_pml4, pml4_index(virt), flags);
    pd = ensure_next_table(pdpt, pdpt_index(virt), flags);
    pd->entries[pd_index(virt)] = phys | flags | PTE_PRESENT | PTE_HUGE;
    spinlock_release(&vmm_lock);
    return 0;
}

int vmm_map_range(uint64_t virt, uint64_t phys, uint64_t length,
                  uint64_t flags, int huge)
{
    uint64_t offset = 0;

    while (offset < length) {
        if (huge &&
            ((virt + offset) & (HUGE_PAGE_SIZE - 1)) == 0 &&
            ((phys + offset) & (HUGE_PAGE_SIZE - 1)) == 0 &&
            length - offset >= HUGE_PAGE_SIZE) {
            if (vmm_map_huge_2m(virt + offset, phys + offset, flags) != 0)
                return -1;
            offset += HUGE_PAGE_SIZE;
        } else {
            if (vmm_map_page(virt + offset, phys + offset, flags) != 0)
                return -1;
            offset += PAGE_SIZE;
        }
    }

    return 0;
}

static uint64_t direct_map_size(void)
{
    const struct pmm_state *state = pmm_get_state();
    uint64_t size = state->highest_pfn << PAGE_SHIFT;

    if (size < 0x100000000ULL)
        size = 0x100000000ULL;

    return size;
}

void vmm_init(void)
{
    uint64_t ram_size = direct_map_size();
    uint64_t old_cr3;

    kernel_pml4 = alloc_table();

    if (vmm_map_range(0, 0, 0x40000000ULL,
                      PTE_WRITABLE | PTE_GLOBAL, VMM_MAP_2M) != 0)
        panic("failed identity map");

    if (vmm_map_range(KERNEL_BASE, 0, 0x40000000ULL,
                      PTE_WRITABLE | PTE_GLOBAL, VMM_MAP_2M) != 0)
        panic("failed kernel base map");

    if (vmm_map_range(PHYS_DIRECT_MAP_BASE, 0, ram_size,
                      PTE_WRITABLE | PTE_GLOBAL, VMM_MAP_2M) != 0)
        panic("failed direct map");

    old_cr3 = vmm_read_cr3();
    vmm_load_cr3(virt_to_phys((uintptr_t)kernel_pml4));
    vmm_ready = 1;
    printk("vmm: cr3=%p previous=%p direct_map=%lu MiB\n",
           (void *)(uintptr_t)virt_to_phys((uintptr_t)kernel_pml4),
           (void *)(uintptr_t)old_cr3,
           (unsigned long)(ram_size / (1024 * 1024)));
}

uint64_t vmm_get_phys(uint64_t virt)
{
    struct page_table *pdpt, *pd, *pt;
    uint64_t entry;

    entry = kernel_pml4->entries[pml4_index(virt)];
    if (!(entry & PTE_PRESENT)) return (uint64_t)-1;

    pdpt = entry_table(entry);
    entry = pdpt->entries[pdpt_index(virt)];
    if (!(entry & PTE_PRESENT)) return (uint64_t)-1;
    if (entry & PTE_HUGE) return (entry & PTE_ADDR_MASK) + (virt & ((1ULL << 30) - 1));

    pd = entry_table(entry);
    entry = pd->entries[pd_index(virt)];
    if (!(entry & PTE_PRESENT)) return (uint64_t)-1;
    if (entry & PTE_HUGE) return (entry & PTE_ADDR_MASK) + (virt & (HUGE_PAGE_SIZE - 1));

    pt = entry_table(entry);
    entry = pt->entries[pt_index(virt)];
    if (!(entry & PTE_PRESENT)) return (uint64_t)-1;

    return (entry & PTE_ADDR_MASK) + (virt & (PAGE_SIZE - 1));
}

int vmm_unmap_page(uint64_t virt)
{
    struct page_table *pdpt, *pd, *pt;
    uint64_t entry;

    if (virt & (PAGE_SIZE - 1)) return -1;

    spinlock_acquire(&vmm_lock);
    entry = kernel_pml4->entries[pml4_index(virt)];
    if (!(entry & PTE_PRESENT)) { spinlock_release(&vmm_lock); return 0; }

    pdpt = entry_table(entry);
    entry = pdpt->entries[pdpt_index(virt)];
    if (!(entry & PTE_PRESENT)) { spinlock_release(&vmm_lock); return 0; }

    pd = entry_table(entry);
    entry = pd->entries[pd_index(virt)];
    if (!(entry & PTE_PRESENT) || (entry & PTE_HUGE)) { spinlock_release(&vmm_lock); return -1; }

    pt = entry_table(entry);
    if (pt->entries[pt_index(virt)] & PTE_PRESENT) {
        pt->entries[pt_index(virt)] = 0;
        tlb_flush_single(virt);
    }
    spinlock_release(&vmm_lock);
    return 0;
}

int vmm_unmap_huge_2m(uint64_t virt)
{
    struct page_table *pdpt, *pd;
    uint64_t entry;

    if (virt & (HUGE_PAGE_SIZE - 1)) return -1;

    spinlock_acquire(&vmm_lock);
    entry = kernel_pml4->entries[pml4_index(virt)];
    if (!(entry & PTE_PRESENT)) { spinlock_release(&vmm_lock); return 0; }

    pdpt = entry_table(entry);
    entry = pdpt->entries[pdpt_index(virt)];
    if (!(entry & PTE_PRESENT)) { spinlock_release(&vmm_lock); return 0; }

    pd = entry_table(entry);
    entry = pd->entries[pd_index(virt)];
    if (!(entry & PTE_PRESENT) || !(entry & PTE_HUGE)) { spinlock_release(&vmm_lock); return -1; }

    pd->entries[pd_index(virt)] = 0;
    tlb_flush_single(virt);
    spinlock_release(&vmm_lock);
    return 0;
}

int vmm_unmap_range(uint64_t virt, uint64_t length)
{
    uint64_t offset = 0;

    while (offset < length) {
        uint64_t curr = virt + offset;
        uint64_t phys = vmm_get_phys(curr);

        if (phys == (uint64_t)-1) {
            offset += PAGE_SIZE;
            continue;
        }

        if (((curr & (HUGE_PAGE_SIZE - 1)) == 0) &&
            ((phys & (HUGE_PAGE_SIZE - 1)) == 0) &&
            (length - offset >= HUGE_PAGE_SIZE)) {
            
            struct page_table *pdpt = entry_table(kernel_pml4->entries[pml4_index(curr)]);
            struct page_table *pd = entry_table(pdpt->entries[pdpt_index(curr)]);
            
            if (pd->entries[pd_index(curr)] & PTE_HUGE) {
                vmm_unmap_huge_2m(curr);
                offset += HUGE_PAGE_SIZE;
                continue;
            }
        }
        
        vmm_unmap_page(curr);
        offset += PAGE_SIZE;
    }

    return 0;
}

struct page_table *vmm_get_kernel_pml4(void)
{
    return kernel_pml4;
}

struct page_table *vmm_create_user_pml4(void)
{
    void *phys = pmm_alloc_page();
    if (!phys) return NULL;

    struct page_table *pml4 = (struct page_table *)phys_to_virt((uintptr_t)phys);
    memset(pml4, 0, sizeof(*pml4));

    /* Clone kernel half (entries 256-511) */
    for (int i = 256; i < 512; i++) {
        pml4->entries[i] = kernel_pml4->entries[i];
    }

    return pml4;
}

int vmm_map_page_in(struct page_table *pml4, uint64_t virt, uint64_t phys, uint64_t flags)
{
    struct page_table *pdpt, *pd, *pt;
    uint64_t entry;

    spinlock_acquire(&vmm_lock);

    /* PML4 -> PDPT */
    entry = pml4->entries[pml4_index(virt)];
    if (!(entry & PTE_PRESENT)) {
        void *table_phys = pmm_alloc_page();
        if (!table_phys) { spinlock_release(&vmm_lock); return -1; }
        memset(phys_to_ptr((uintptr_t)table_phys), 0, PAGE_SIZE);
        pml4->entries[pml4_index(virt)] = (uint64_t)(uintptr_t)table_phys | PTE_PRESENT | PTE_WRITABLE | PTE_USER;
        entry = pml4->entries[pml4_index(virt)];
    }
    pdpt = entry_table(entry);

    /* PDPT -> PD */
    entry = pdpt->entries[pdpt_index(virt)];
    if (!(entry & PTE_PRESENT)) {
        void *table_phys = pmm_alloc_page();
        if (!table_phys) { spinlock_release(&vmm_lock); return -1; }
        memset(phys_to_ptr((uintptr_t)table_phys), 0, PAGE_SIZE);
        pdpt->entries[pdpt_index(virt)] = (uint64_t)(uintptr_t)table_phys | PTE_PRESENT | PTE_WRITABLE | PTE_USER;
        entry = pdpt->entries[pdpt_index(virt)];
    }
    pd = entry_table(entry);

    /* PD -> PT */
    entry = pd->entries[pd_index(virt)];
    if (!(entry & PTE_PRESENT)) {
        void *table_phys = pmm_alloc_page();
        if (!table_phys) { spinlock_release(&vmm_lock); return -1; }
        memset(phys_to_ptr((uintptr_t)table_phys), 0, PAGE_SIZE);
        pd->entries[pd_index(virt)] = (uint64_t)(uintptr_t)table_phys | PTE_PRESENT | PTE_WRITABLE | PTE_USER;
        entry = pd->entries[pd_index(virt)];
    }
    pt = entry_table(entry);

    /* PT -> Page */
    pt->entries[pt_index(virt)] = (phys & PTE_ADDR_MASK) | flags | PTE_PRESENT;
    tlb_flush_single(virt);

    spinlock_release(&vmm_lock);
    return 0;
}

int vmm_handle_page_fault(uint64_t addr, uint64_t error_code)
{
    /* Demand paging for user space */
    if (!(error_code & 4)) {
        /* Kernel page fault - let the panic handler take it */
        return -1;
    }

    /* 
     * Handle Copy-on-Write (CoW):
     * If the fault is a protection violation (error_code & 1) and a write (error_code & 2),
     * check if the page is read-only but has multiple references.
     */
    if ((error_code & 1) && (error_code & 2)) {
        struct page_table *pml4 = (struct page_table *)phys_to_virt(vmm_read_cr3());
        uint64_t page_addr = addr & ~(PAGE_SIZE - 1);
        uint64_t phys = vmm_get_phys(page_addr);
        
        if (phys != (uint64_t)-1 && pmm_page_get_ref((void *)(uintptr_t)phys) > 1) {
            /* CoW trigger! */
            void *new_phys = pmm_alloc_page();
            if (!new_phys) return -1;
            
            memcpy(phys_to_ptr((uintptr_t)new_phys), phys_to_ptr(phys), PAGE_SIZE);
            
            /* Unmap old, map new with WRITABLE */
            vmm_unmap_page(page_addr);
            vmm_map_page_in(pml4, page_addr, (uint64_t)new_phys, PTE_WRITABLE | PTE_USER);
            
            /* Dereference old page (will not free it because ref > 1) */
            pmm_page_unref((void *)(uintptr_t)phys);
            return 0;
        }
    }

    /* Demand paging for: ... */

    /* 
     * Demand paging via VMAs:
     * Check if the address belongs to a VMA of the current process.
     */
    struct process *proc = process_current();
    if (proc) {
        struct vma *vma;
        list_for_each_entry(vma, &proc->vmas, node) {
            if (addr >= vma->start && addr < vma->end) {
                uint64_t page_addr = addr & ~(PAGE_SIZE - 1);
                void *phys = pmm_alloc_page();
                if (!phys) return -1;

                void *virt = phys_to_ptr((uintptr_t)phys);
                memset(virt, 0, PAGE_SIZE);

                if (vma->swapped) {
                    /* Swap-in: restore page from swap device */
                    if (swap_in(vma->swap_id, phys) < 0) {
                        pmm_free_page(phys);
                        return -1;
                    }
                    vma->swapped = 0;
                } else if (vma->file) {
                    /* Lazy load from file */
                    uint64_t offset = page_addr - vma->start;
                    /* vfs_read would be called here */
                }

                struct page_table *pml4 = (struct page_table *)phys_to_virt(vmm_read_cr3());
                if (vmm_map_page_in(pml4, page_addr, (uint64_t)phys, vma->flags | PTE_USER) == 0) {
                    return 0;
                }
                pmm_free_page(phys);
                return -1;
            }
        }
    }

    /* Fallback to legacy heap/stack checks (which should also be VMAs eventually) */

    return -1;
}

int vmm_copy_address_space(struct page_table *dst_pml4, struct page_table *src_pml4)
{
    spinlock_acquire(&vmm_lock);
    
    /* Iterate through user-space PML4 entries (0-255) */
    for (int i = 0; i < 256; i++) {
        uint64_t pml4e = src_pml4->entries[i];
        if (!(pml4e & PTE_PRESENT)) continue;
        
        struct page_table *src_pdpt = entry_table(pml4e);
        void *dst_pdpt_phys = pmm_alloc_page();
        memset(phys_to_ptr((uintptr_t)dst_pdpt_phys), 0, PAGE_SIZE);
        dst_pml4->entries[i] = (uint64_t)dst_pdpt_phys | (pml4e & 0xFFF);
        struct page_table *dst_pdpt = (struct page_table *)phys_to_virt((uintptr_t)dst_pdpt_phys);
        
        for (int j = 0; j < 512; j++) {
            uint64_t pdpte = src_pdpt->entries[j];
            if (!(pdpte & PTE_PRESENT)) continue;
            
            struct page_table *src_pd = entry_table(pdpte);
            void *dst_pd_phys = pmm_alloc_page();
            memset(phys_to_ptr((uintptr_t)dst_pd_phys), 0, PAGE_SIZE);
            dst_pdpt->entries[j] = (uint64_t)dst_pd_phys | (pdpte & 0xFFF);
            struct page_table *dst_pd = (struct page_table *)phys_to_virt((uintptr_t)dst_pd_phys);
            
            for (int k = 0; k < 512; k++) {
                uint64_t pde = src_pd->entries[k];
                if (!(pde & PTE_PRESENT)) continue;
                
                struct page_table *src_pt = entry_table(pde);
                void *dst_pt_phys = pmm_alloc_page();
                memset(phys_to_ptr((uintptr_t)dst_pt_phys), 0, PAGE_SIZE);
                dst_pd->entries[k] = (uint64_t)dst_pt_phys | (pde & 0xFFF);
                struct page_table *dst_pt = (struct page_table *)phys_to_virt((uintptr_t)dst_pt_phys);
                
                for (int l = 0; l < 512; l++) {
                    uint64_t pte = src_pt->entries[l];
                    if (!(pte & PTE_PRESENT)) continue;
                    
                    uint64_t phys = pte & PTE_ADDR_MASK;
                    
                    /* If page is writable, mark it read-only for CoW */
                    if (pte & PTE_WRITABLE) {
                        pte &= ~PTE_WRITABLE;
                        src_pt->entries[l] = pte;
                    }
                    
                    dst_pt->entries[l] = pte;
                    pmm_page_ref((void *)phys);
                }
            }
        }
    }
    
    tlb_flush_all();
    spinlock_release(&vmm_lock);
    return 0;
}

void vmm_add_vma(struct process *proc, uint64_t start, uint64_t end, uint64_t flags, struct file *file, uint64_t offset)
{
    struct vma *vma = kmalloc(sizeof(struct vma));
    vma->start = start;
    vma->end = end;
    vma->flags = flags;
    vma->file = file;
    vma->file_offset = offset;
    vma->swap_id = 0;
    vma->swapped = 0;
    list_add_tail(&vma->node, &proc->vmas);
}

int vmm_unmap_page_in(struct page_table *pml4, uint64_t virt)
{
    struct page_table *pdpt, *pd, *pt;
    uint64_t entry;

    spinlock_acquire(&vmm_lock);

    entry = pml4->entries[pml4_index(virt)];
    if (!(entry & PTE_PRESENT)) { spinlock_release(&vmm_lock); return 0; }
    pdpt = entry_table(entry);

    entry = pdpt->entries[pdpt_index(virt)];
    if (!(entry & PTE_PRESENT)) { spinlock_release(&vmm_lock); return 0; }
    pd = entry_table(entry);

    entry = pd->entries[pd_index(virt)];
    if (!(entry & PTE_PRESENT) || (entry & PTE_HUGE)) { spinlock_release(&vmm_lock); return -1; }
    pt = entry_table(entry);

    if (pt->entries[pt_index(virt)] & PTE_PRESENT) {
        pt->entries[pt_index(virt)] = 0;
        tlb_flush_single(virt);
    }

    spinlock_release(&vmm_lock);
    return 0;
}

void *vmm_mmap(struct process *proc, uint64_t addr, uint64_t length,
               uint64_t flags, struct file *file, uint64_t offset)
{
    if (addr == 0) {
        /* Find free space */
        addr = 0x100000000ULL; /* Start above 4GB */
        struct vma *vma;
        list_for_each_entry(vma, &proc->vmas, node) {
            if (vma->end > addr) addr = vma->end;
        }
    }

    /* Align to page boundary */
    addr = addr & ~(PAGE_SIZE - 1);
    length = (length + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);

    /* Create VMA */
    uint64_t vma_flags = VMA_USER;
    if (flags & VMA_WRITE) vma_flags |= VMA_WRITE;
    if (flags & VMA_ANON) vma_flags |= VMA_ANON;
    if (file) vma_flags |= VMA_SHARED;

    vmm_add_vma(proc, addr, addr + length, vma_flags, file, offset);

    /* For anonymous mappings, don't map yet (lazy) */
    if (flags & VMA_ANON) {
        return (void *)addr;
    }

    /* For file-backed mappings, map the first page eagerly */
    if (file) {
        void *phys = pmm_alloc_page();
        if (!phys) return NULL;
        memset(phys_to_ptr((uintptr_t)phys), 0, PAGE_SIZE);

        /* vfs_read would be called here to fill the page */

        vmm_map_page_in(proc->pml4, addr, (uint64_t)(uintptr_t)phys,
                        PTE_USER | PTE_WRITABLE);
    }

    return (void *)addr;
}

int vmm_munmap(struct process *proc, uint64_t addr, uint64_t length)
{
    addr = addr & ~(PAGE_SIZE - 1);
    length = (length + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);

    struct vma *vma;
    list_for_each_entry(vma, &proc->vmas, node) {
        if (addr >= vma->start && addr < vma->end) {
            /* Found the VMA — unmap all pages in range */
            for (uint64_t a = addr; a < addr + length && a < vma->end; a += PAGE_SIZE) {
                uint64_t phys = vmm_get_phys(a);
                if (phys != (uint64_t)-1) {
                    vmm_unmap_page_in(proc->pml4, a);
                    pmm_free_page((void *)(uintptr_t)phys);
                }
            }

            /* Adjust VMA boundaries */
            if (addr <= vma->start && addr + length >= vma->end) {
                /* Unmap entire VMA */
                list_del(&vma->node);
                kfree(vma);
            } else if (addr <= vma->start) {
                vma->start = addr + length;
            } else if (addr + length >= vma->end) {
                vma->end = addr;
            }

            return 0;
        }
    }

    return -1;
}
