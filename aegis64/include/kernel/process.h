#ifndef AEGIS64_KERNEL_PROCESS_H
#define AEGIS64_KERNEL_PROCESS_H

#include <kernel/types.h>
#include <mm/vmm.h>
#include <sched/thread.h>
#include <lib/list.h>

#define PROCESS_NAME_MAX 32
#define USER_STACK_BASE  0x00007FFFFFFFE000ULL
#define USER_STACK_SIZE  (PAGE_SIZE * 16)  /* 64 KB */
#define USER_HEAP_BASE   0x0000400000000000ULL

enum process_state {
    PROC_RUNNING,
    PROC_ZOMBIE,
};

#define NSIG 32
#define SIGKILL 9
#define SIGTERM 15
#define SIGINT  2

struct process {
    uint32_t pid;
    char name[PROCESS_NAME_MAX];
    enum process_state state;
    struct page_table *pml4;      /* user-space page tables */
    uint64_t pml4_phys;
    struct thread *main_thread;
    uint64_t heap_start;
    uint64_t heap_brk;
    struct list_head vmas;
    uint32_t pending_signals;
    void (*sig_handlers[NSIG])(int);
    int exit_code;
    struct process *next;
};

void process_init(void);

/*
 * Create a new process from an ELF image in memory.
 * The process gets its own address space and a user-mode thread.
 */
struct process *process_create(const char *name, const void *elf_image,
                                uint64_t elf_size);

struct process *process_current(void);
struct process *process_get_by_pid(uint32_t pid);

#endif
