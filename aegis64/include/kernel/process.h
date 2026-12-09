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
#define MAX_FD           64

enum process_state {
    PROC_RUNNING,
    PROC_ZOMBIE,
};

#define NSIG 32
#define SIGKILL 9
#define SIGTERM 15
#define SIGINT  2

/* File descriptor entry */
struct fd_entry {
    int used;
    int type;           /* 0=file, 1=pipe, 2=socket */
    uint64_t offset;
    struct vfs_node *node;
    void *priv;
};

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
    struct fd_entry fds[MAX_FD];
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
struct process *process_get_list(void);

void process_send_signal(struct process *proc, int signum);
void process_handle_signals(void);

/* File descriptor management */
int process_fd_alloc(struct process *proc, int type, struct vfs_node *node, void *priv);
struct fd_entry *process_fd_get(struct process *proc, int fd);
void process_fd_close(struct process *proc, int fd);

#endif
