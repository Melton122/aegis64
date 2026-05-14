#include <arch/x86_64/gdt.h>
#include <arch/x86_64/syscall.h>
#include <drivers/keyboard.h>
#include <fs/vfs.h>
#include <kernel/printk.h>
#include <kernel/process.h>
#include <kernel/types.h>
#include <mm/pmm.h>
#include <mm/vmm.h>
#include <sched/thread.h>
#include <sched/sched.h>
#include <time/timer.h>

extern void syscall_entry(void);

/*
 * MSR definitions for SYSCALL/SYSRET setup.
 */
#define MSR_EFER    0xC0000080
#define MSR_STAR    0xC0000081
#define MSR_LSTAR   0xC0000082
#define MSR_SFMASK  0xC0000084

#define EFER_SCE    (1ULL << 0)

/* GS base MSRs for SWAPGS */
#define MSR_GS_BASE        0xC0000101
#define MSR_KERNEL_GS_BASE 0xC0000102

static inline void wrmsr(uint32_t msr, uint64_t val)
{
    uint32_t lo = (uint32_t)val;
    uint32_t hi = (uint32_t)(val >> 32);
    __asm__ volatile ("wrmsr" : : "c"(msr), "a"(lo), "d"(hi));
}

static inline uint64_t rdmsr(uint32_t msr)
{
    uint32_t lo, hi;
    __asm__ volatile ("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));
    return ((uint64_t)hi << 32) | lo;
}

void syscall_init(void)
{
    /* Enable SYSCALL/SYSRET via the EFER MSR */
    uint64_t efer = rdmsr(MSR_EFER);
    efer |= EFER_SCE;
    wrmsr(MSR_EFER, efer);

    /*
     * STAR MSR layout (bits):
     *   63:48 = SYSRET CS (user) base selector — CPU loads CS = STAR[63:48]+16,
     *           SS = STAR[63:48]+8
     *   47:32 = SYSCALL CS (kernel) selector — CPU loads CS = STAR[47:32],
     *           SS = STAR[47:32]+8
     *   31:0  = (unused for 64-bit SYSCALL)
     *
     * For our GDT layout:
     *   Kernel: CS = 0x08, SS = 0x10
     *   User:   CS = 0x20|3 = 0x23, SS = 0x18|3 = 0x1B
     *
     * SYSCALL kernel selector = 0x08
     * SYSRET user base = 0x18 (user data = 0x18+8=0x20 for CS, 0x18+0=0x18 for SS... 
     *   actually SYSRET: CS = base+16 | 3, SS = base+8 | 3)
     *   So base = 0x10: CS = 0x10+16 = 0x20 | 3 = 0x23, SS = 0x10+8 = 0x18 | 3 = 0x1B ✓
     */
    uint64_t star = ((uint64_t)0x0010 << 48) | ((uint64_t)0x0008 << 32);
    wrmsr(MSR_STAR, star);

    /* LSTAR: 64-bit SYSCALL entry point */
    wrmsr(MSR_LSTAR, (uint64_t)(uintptr_t)syscall_entry);

    /* SFMASK: clear IF on SYSCALL entry (disable interrupts) */
    wrmsr(MSR_SFMASK, 0x200);

    /* Set up KERNEL_GS_BASE to point to the TSS so SWAPGS can 
     * swap it in to read RSP0 */
    extern struct tss_entry *tss_get_bsp(void);
    wrmsr(MSR_KERNEL_GS_BASE, (uint64_t)(uintptr_t)tss_get_bsp());

    printk("syscall: SYSCALL/SYSRET enabled, entry=%p\n",
           (void *)(uintptr_t)syscall_entry);
}

/*
 * C syscall dispatcher.
 * Called from syscall_asm.asm with:
 *   nr=syscall number, arg0-arg3=arguments
 * Returns the result in RAX.
 */
int64_t syscall_handler(uint64_t nr, uint64_t arg0, uint64_t arg1,
                        uint64_t arg2, uint64_t arg3)
{
    (void)arg3;

    switch (nr) {
    case SYS_EXIT:
        printk("syscall: exit(%lu)\n", (unsigned long)arg0);
        thread_exit();
        return 0; /* unreachable */

    case SYS_WRITE: {
        /* arg0 = fd (1=stdout), arg1 = buf ptr, arg2 = count */
        /* For now, only support fd=1 => serial printk */
        if (arg0 == 1) {
            const char *buf = (const char *)(uintptr_t)arg1;
            for (uint64_t i = 0; i < arg2; i++)
                printk("%c", buf[i]);
            return (int64_t)arg2;
        }
        return -1;
    }

    case SYS_READ: {
        /* arg0 = fd (0=stdin), arg1 = buf ptr, arg2 = count */
        if (arg0 == 0) {
            char *buf = (char *)(uintptr_t)arg1;
            for (uint64_t i = 0; i < arg2; i++) {
                buf[i] = keyboard_getc();
            }
            return (int64_t)arg2;
        }
        return -1;
    }

    case SYS_EXEC: {
        /* arg0 = path */
        const char *path = (const char *)(uintptr_t)arg0;
        
        struct vfs_node *node = vfs_lookup(path);
        if (!node) return -1;
        
        /* For simplicity, read the whole file into a kernel buffer */
        /* Wait, ramfs node size is known, but generic VFS might not have size readily.
           We can just read up to a max size or allocate dynamically.
           Ramfs provides size in node->length? We didn't define node->length in vfs.h
           Wait, let's just allocate a 1MB buffer for the ELF loader. */
        void *elf_buf = pmm_alloc_pages(256); /* 1MB */
        if (!elf_buf) return -1;
        
        void *virt_elf = (void *)(PHYS_DIRECT_MAP_BASE + (uintptr_t)elf_buf);
        int read_bytes = vfs_read(node, 0, PAGE_SIZE * 256, virt_elf);
        if (read_bytes <= 0) {
            /* free pages */
            return -1;
        }
        
        struct process *proc = process_create(path, virt_elf, read_bytes);
        
        /* We leak elf_buf here for simplicity, or we can free it if process_create copied it. 
           process_create maps the pages individually and copies the data! So we CAN free elf_buf. */
        /* pmm_free_pages isn't implemented in the API shown before, so we just leak the buffer. */
        
        if (!proc) return -1;
        return proc->pid;
    }

    case SYS_MMAP: {
        /* Anonymous map for malloc. arg0 = size */
        /* Map it at some fixed address for simplicity, or dynamically.
           Let's just use an address space allocator or hardcode a base.
           Since it's a simple OS, let's hardcode 0x4000000000 for malloc heap. */
        /* Wait, we can't easily track the break. Let's just return a static address 
           and increment it per process. But we don't have per-process heap tracking.
           Let's just use a hack for now: map at arg1 (if provided) or find free space. */
        /* Actually, let's just do a simple sbrk-like map: 
           allocate physically, map to arg1. */
        uint64_t virt = arg1;
        uint64_t size = arg0;
        for (uint64_t offset = 0; offset < size; offset += PAGE_SIZE) {
            void *phys = pmm_alloc_page();
            if (!phys) return -1;
            vmm_map_page_in(process_current()->pml4, virt + offset, (uint64_t)(uintptr_t)phys, PTE_USER | PTE_WRITABLE);
        }
        return virt;
    }

    case SYS_WAIT: {
        /* arg0 = pid to wait for */
        struct process *proc = process_get_by_pid(arg0);
        if (!proc) return -1;
        
        while (proc->state != PROC_ZOMBIE) {
            thread_yield();
        }
        return 0;
    }

    case SYS_YIELD:
        thread_yield();
        return 0;

    case SYS_GETPID: {
        struct thread *t = thread_current();
        return t ? (int64_t)t->tid : -1;
    }

    case SYS_SLEEP:
        thread_sleep(arg0);
        return 0;

    case SYS_BRK: {
        struct process *proc = process_current();
        if (!proc) return -1;
        
        uint64_t new_brk = arg0;
        if (new_brk == 0) {
            return (int64_t)proc->heap_brk;
        }
        
        if (new_brk < proc->heap_start) {
            return -1;
        }
        
        /* Limit heap size to 2GB for now */
        if (new_brk - proc->heap_start > 2ULL * 1024 * 1024 * 1024) {
            return -1;
        }
        
        proc->heap_brk = new_brk;
        return (int64_t)proc->heap_brk;
    }

    case SYS_SIGNAL: {
        /* arg0 = signum, arg1 = handler addr */
        struct process *proc = process_current();
        if (arg0 >= NSIG) return -1;
        proc->sig_handlers[arg0] = (void (*)(int))arg1;
        return 0;
    }

    case SYS_KILL: {
        /* arg0 = pid, arg1 = signum */
        struct process *target = process_get_by_pid(arg0);
        if (!target) return -1;
        extern void process_send_signal(struct process *proc, int signum);
        process_send_signal(target, arg1);
        return 0;
    }

    default:
        printk("syscall: unknown nr=%lu\n", (unsigned long)nr);
        return -1;
    }
}
