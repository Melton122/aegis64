#include <kernel/elf.h>
#include <kernel/layout.h>
#include <kernel/panic.h>
#include <kernel/printk.h>
#include <kernel/process.h>
#include <lib/string.h>
#include <mm/pmm.h>
#include <mm/slab.h>
#include <mm/vmm.h>
#include <sched/sched.h>
#include <sched/thread.h>
#include <arch/x86_64/paging.h>

static struct kmem_cache *process_cache;
static uint32_t next_pid = 1;
static struct process *process_list = NULL;

struct thread_data {
    uint64_t entry;
    struct process *proc;
};

static void user_entry_wrapper(void *arg)
{
    struct thread_data *data = arg;
    extern void enter_user_mode(uint64_t rip, uint64_t rsp);
    uint64_t entry_addr = data->entry;
    struct process *proc = data->proc;

    kfree(data);
    vmm_load_cr3(proc->pml4_phys);
    enter_user_mode(entry_addr, USER_STACK_BASE);
}

void process_init(void)
{
    process_cache = kmem_cache_create("process", sizeof(struct process), __alignof__(struct process));
    if (!process_cache) panic("process: failed to create cache");
    printk("process: initialized\n");
}

struct process *process_create(const char *name, const void *elf_image, uint64_t elf_size)
{
    if (elf_validate(elf_image, elf_size) != 0) {
        printk("process: elf_validate failed\n");
        return NULL;
    }

    struct process *proc = kmem_cache_alloc(process_cache);
    if (!proc) {
        printk("process: kmem_cache_alloc failed\n");
        return NULL;
    }

    memset(proc, 0, sizeof(*proc));
    proc->pid = next_pid++;
    strncpy(proc->name, name, PROCESS_NAME_MAX - 1);
    proc->state = PROC_RUNNING;
    list_init(&proc->vmas);

    /* Create address space */
    proc->pml4 = vmm_create_user_pml4();
    if (!proc->pml4) {
        printk("process: vmm_create_user_pml4 failed\n");
        kmem_cache_free(process_cache, proc);
        return NULL;
    }
    proc->pml4_phys = virt_to_phys((uintptr_t)proc->pml4);

    uint64_t max_vaddr = 0;

    /* Load ELF segments */
    uint16_t ph_count;
    const struct elf64_phdr *phdrs = elf_phdrs(elf_image, &ph_count);
    printk("process: loading %d program headers\n", ph_count);
    
    for (uint16_t i = 0; i < ph_count; i++) {
        if (phdrs[i].type != PT_LOAD) continue;

        uint64_t vaddr = phdrs[i].vaddr;
        uint64_t memsz = phdrs[i].memsz;
        uint64_t filesz = phdrs[i].filesz;
        uint64_t offset = phdrs[i].offset;

        printk("process: PT_LOAD vaddr=%p memsz=%lu filesz=%lu\n", (void *)vaddr, memsz, filesz);

        /* Map and copy */
        for (uint64_t page = 0; page < memsz; page += PAGE_SIZE) {
            void *phys = pmm_alloc_page();
            if (!phys) panic("process: OOM loading ELF");
            
            vmm_map_page_in(proc->pml4, vaddr + page, (uint64_t)(uintptr_t)phys, PTE_USER | PTE_WRITABLE);
            
            void *virt = (void *)phys_to_virt((uintptr_t)phys);
            memset(virt, 0, PAGE_SIZE);
            
            if (page < filesz) {
                uint64_t to_copy = (filesz - page > PAGE_SIZE) ? PAGE_SIZE : (filesz - page);
                memcpy(virt, (const uint8_t *)elf_image + offset + page, to_copy);
            }
        }
        
        if (vaddr + memsz > max_vaddr)
            max_vaddr = vaddr + memsz;
    }

    /* Set up heap just after ELF segments, aligned to page */
    proc->heap_start = (max_vaddr + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
    if (proc->heap_start < USER_HEAP_BASE)
        proc->heap_start = USER_HEAP_BASE;
    proc->heap_brk = proc->heap_start;

    /* Create user stack */
    for (uint64_t page = 0; page < USER_STACK_SIZE; page += PAGE_SIZE) {
        void *phys = pmm_alloc_page();
        if (!phys) panic("process: OOM allocating user stack");
        vmm_map_page_in(proc->pml4, USER_STACK_BASE - USER_STACK_SIZE + page, (uint64_t)(uintptr_t)phys, PTE_USER | PTE_WRITABLE);
    }

    uint64_t entry = elf_entry(elf_image);
    printk("process: entry point=%p\n", (void *)entry);

    /* Create main thread */
    struct thread_data *td = kmalloc(sizeof(*td));
    if (!td)
        panic("process: failed to allocate thread data");

    td->entry = entry;
    td->proc = proc;

    proc->main_thread = thread_create(name, user_entry_wrapper, td);
    if (!proc->main_thread) {
        printk("process: thread_create failed\n");
        kfree(td);

        /* Clean up user page tables and mapped pages */
        for (int i = 0; i < 256; i++) {
            uint64_t pml4e = proc->pml4->entries[i];
            if (!(pml4e & PTE_PRESENT)) continue;

            struct page_table *pdpt = (struct page_table *)phys_to_virt(pml4e & PTE_ADDR_MASK);
            for (int j = 0; j < 512; j++) {
                uint64_t pdpte = pdpt->entries[j];
                if (!(pdpte & PTE_PRESENT)) continue;

                struct page_table *pd = (struct page_table *)phys_to_virt(pdpte & PTE_ADDR_MASK);
                for (int k = 0; k < 512; k++) {
                    uint64_t pde = pd->entries[k];
                    if (!(pde & PTE_PRESENT)) continue;
                    if (pde & PTE_HUGE) {
                        pmm_free_page((void *)(uintptr_t)(pde & PTE_ADDR_MASK));
                        continue;
                    }

                    struct page_table *pt = (struct page_table *)phys_to_virt(pde & PTE_ADDR_MASK);
                    for (int l = 0; l < 512; l++) {
                        if (pt->entries[l] & PTE_PRESENT) {
                            pmm_free_page((void *)(uintptr_t)(pt->entries[l] & PTE_ADDR_MASK));
                        }
                    }
                    pmm_free_page((void *)(uintptr_t)(pde & PTE_ADDR_MASK));
                }
                pmm_free_page((void *)(uintptr_t)(pdpte & PTE_ADDR_MASK));
            }
            pmm_free_page((void *)(uintptr_t)(pml4e & PTE_ADDR_MASK));
        }
        pmm_free_page((void *)(uintptr_t)proc->pml4_phys);

        kmem_cache_free(process_cache, proc);
        return NULL;
    }
    
    proc->main_thread->process = proc;
    printk("process: thread created, pid=%d tid=%d\n", proc->pid, proc->main_thread->tid);

    /* Add to process list */
    proc->next = process_list;
    process_list = proc;

    printk("process: created pid=%d name='%s'\n", proc->pid, proc->name);
    return proc;
}

struct process *process_get_by_pid(uint32_t pid)
{
    struct process *curr = process_list;
    while (curr) {
        if (curr->pid == pid) return curr;
        curr = curr->next;
    }
    return NULL;
}

struct process *process_current(void)
{
    struct thread *t = thread_current();
    return t ? t->process : NULL;
}

struct process *process_get_list(void)
{
    return process_list;
}

void process_send_signal(struct process *proc, int signum)
{
    if (signum >= NSIG) return;
    proc->pending_signals |= (1 << signum);
    printk("process: sent signal %d to pid %d\n", signum, proc->pid);
}

void process_handle_signals(void)
{
    struct process *proc = process_current();
    if (!proc || proc->pending_signals == 0) return;

    for (int i = 0; i < NSIG; i++) {
        if (proc->pending_signals & (1 << i)) {
            proc->pending_signals &= ~(1 << i);

            if (proc->sig_handlers[i]) {
                printk("process: pid %d calling handler for signal %d\n", proc->pid, i);
            } else {
                if (i == SIGKILL || i == SIGTERM || i == SIGINT) {
                    printk("process: pid %d terminated by signal %d\n", proc->pid, i);
                    proc->state = PROC_ZOMBIE;
                    proc->exit_code = -i;
                    thread_exit();
                }
            }
        }
    }
}

/* File descriptor management */
int process_fd_alloc(struct process *proc, int type, struct vfs_node *node, void *priv)
{
    if (!proc) return -1;

    for (int i = 3; i < MAX_FD; i++) {
        if (!proc->fds[i].used) {
            proc->fds[i].used = 1;
            proc->fds[i].type = type;
            proc->fds[i].offset = 0;
            proc->fds[i].node = node;
            proc->fds[i].priv = priv;
            return i;
        }
    }
    return -1;
}

struct fd_entry *process_fd_get(struct process *proc, int fd)
{
    if (!proc || fd < 0 || fd >= MAX_FD) return NULL;
    if (!proc->fds[fd].used) return NULL;
    return &proc->fds[fd];
}

void process_fd_close(struct process *proc, int fd)
{
    if (!proc || fd < 0 || fd >= MAX_FD) return;
    proc->fds[fd].used = 0;
    proc->fds[fd].node = NULL;
    proc->fds[fd].priv = NULL;
}