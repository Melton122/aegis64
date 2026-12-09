#ifndef AEGIS64_MM_VMM_H
#define AEGIS64_MM_VMM_H

#include <arch/x86_64/paging.h>
#include <kernel/layout.h>
#include <kernel/types.h>
#include <lib/list.h>

#define VMM_MAP_4K  0
#define VMM_MAP_2M  1

/* VMA flags */
#define VMA_READ     0x01
#define VMA_WRITE    0x02
#define VMA_EXEC     0x04
#define VMA_USER     0x08
#define VMA_SHARED   0x10
#define VMA_LAZY     0x20  /* Don't map until first access */
#define VMA_ANON     0x40  /* Anonymous (no file backing) */

struct file;
struct process;

struct page_table {
    uint64_t entries[512];
} __attribute__((aligned(PAGE_SIZE)));

struct vma {
    uint64_t start;
    uint64_t end;
    uint64_t flags;
    struct file *file;
    uint64_t file_offset;
    uint64_t swap_id;
    int swapped;
    struct list_head node;
};

void vmm_init(void);
int vmm_map_page(uint64_t virt, uint64_t phys, uint64_t flags);
int vmm_map_huge_2m(uint64_t virt, uint64_t phys, uint64_t flags);
int vmm_map_range(uint64_t virt, uint64_t phys, uint64_t length,
                  uint64_t flags, int huge);
int vmm_unmap_page(uint64_t virt);
int vmm_unmap_huge_2m(uint64_t virt);
int vmm_unmap_range(uint64_t virt, uint64_t length);
uint64_t vmm_get_phys(uint64_t virt);
uintptr_t phys_to_virt(uint64_t phys);
uint64_t virt_to_phys(uintptr_t virt);
void vmm_load_cr3(uint64_t phys);
uint64_t vmm_read_cr3(void);

/* Per-process address space support */
struct page_table *vmm_create_user_pml4(void);
int vmm_map_page_in(struct page_table *pml4, uint64_t virt, uint64_t phys,
                    uint64_t flags);
int vmm_unmap_page_in(struct page_table *pml4, uint64_t virt);
struct page_table *vmm_get_kernel_pml4(void);

int vmm_handle_page_fault(uint64_t addr, uint64_t error_code);
int vmm_copy_address_space(struct page_table *dst_pml4, struct page_table *src_pml4);
void vmm_add_vma(struct process *proc, uint64_t start, uint64_t end, uint64_t flags,
                 struct file *file, uint64_t offset);

/* Memory-mapped files */
void *vmm_mmap(struct process *proc, uint64_t addr, uint64_t length,
               uint64_t flags, struct file *file, uint64_t offset);
int vmm_munmap(struct process *proc, uint64_t addr, uint64_t length);

#endif
