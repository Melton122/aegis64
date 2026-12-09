#include <arch/x86_64/gdt.h>
#include <arch/x86_64/syscall.h>
#include <drivers/keyboard.h>
#include <fs/vfs.h>
#include <kernel/printk.h>
#include <kernel/process.h>
#include <kernel/types.h>
#include <lib/string.h>
#include <mm/pmm.h>
#include <mm/vmm.h>
#include <sched/thread.h>
#include <sched/sched.h>
#include <time/timer.h>
#include <video/fb.h>
#include <mm/pmm.h>

extern void syscall_entry(void);

#define MSR_EFER    0xC0000080
#define MSR_STAR    0xC0000081
#define MSR_LSTAR   0xC0000082
#define MSR_SFMASK  0xC0000084
#define EFER_SCE    (1ULL << 0)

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
    uint64_t efer = rdmsr(MSR_EFER);
    efer |= EFER_SCE;
    wrmsr(MSR_EFER, efer);

    uint64_t star = ((uint64_t)0x0010 << 48) | ((uint64_t)0x0008 << 32);
    wrmsr(MSR_STAR, star);
    wrmsr(MSR_LSTAR, (uint64_t)(uintptr_t)syscall_entry);
    wrmsr(MSR_SFMASK, 0x200);

    extern struct tss_entry *tss_get_bsp(void);
    wrmsr(MSR_KERNEL_GS_BASE, (uint64_t)(uintptr_t)tss_get_bsp());

    printk("syscall: SYSCALL/SYSRET enabled, entry=%p\n",
           (void *)(uintptr_t)syscall_entry);
}

/* Helper: get current process, return NULL + printk if none */
static struct process *cur_proc(void)
{
    struct process *p = process_current();
    return p;
}

int64_t syscall_handler(uint64_t nr, uint64_t arg0, uint64_t arg1,
                        uint64_t arg2, uint64_t arg3)
{
    switch (nr) {

    /* === Process lifecycle === */

    case SYS_EXIT: {
        struct process *p = cur_proc();
        if (p) {
            p->state = PROC_ZOMBIE;
            p->exit_code = (int)arg0;
            /* Close all open FDs */
            for (int i = 0; i < MAX_FD; i++)
                process_fd_close(p, i);
        }
        thread_exit();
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

    case SYS_EXEC: {
        const char *path = (const char *)(uintptr_t)arg0;
        struct process *p = cur_proc();
        if (!p) return -1;

        struct vfs_node *node = vfs_lookup(path);
        if (!node) return -1;

        void *elf_buf = pmm_alloc_pages(256);
        if (!elf_buf) return -1;

        void *virt_elf = (void *)(PHYS_DIRECT_MAP_BASE + (uintptr_t)elf_buf);
        int read_bytes = vfs_read(node, 0, PAGE_SIZE * 256, virt_elf);
        if (read_bytes <= 0) {
            return -1;
        }

        struct process *proc = process_create(path, virt_elf, read_bytes);
        pmm_free_pages(elf_buf, 256);
        if (!proc) return -1;
        return proc->pid;
    }

    case SYS_WAIT: {
        struct process *target = process_get_by_pid(arg0);
        if (!target) return -1;
        while (target->state != PROC_ZOMBIE)
            thread_yield();
        return target->exit_code;
    }

    case SYS_FORK: {
        struct process *parent = cur_proc();
        if (!parent) return -1;

        /* Create child process by cloning parent */
        struct process *child = process_create("child", NULL, 0);
        if (!child) return -1;

        /* Copy FD table */
        for (int i = 0; i < MAX_FD; i++) {
            if (parent->fds[i].used) {
                child->fds[i] = parent->fds[i];
                child->fds[i].offset = 0;
            }
        }

        /* Copy working directory */
        /* child inherits parent's address space (simplified - full copy) */

        return child->pid;
    }

    /* === File descriptors === */

    case SYS_OPEN: {
        const char *path = (const char *)(uintptr_t)arg0;
        int flags = (int)arg1;
        struct process *p = cur_proc();
        if (!p) return -1;

        struct vfs_node *node = vfs_lookup(path);
        if (!node) return -1;

        int type = 0; /* file */
        int fd = process_fd_alloc(p, type, node, NULL);
        if (fd < 0) return -1;

        p->fds[fd].offset = 0;
        p->fds[fd].type = (flags & 3) == 0 ? 0 : 0; /* file type */
        return fd;
    }

    case SYS_CLOSE: {
        struct process *p = cur_proc();
        if (!p) return -1;
        process_fd_close(p, (int)arg0);
        return 0;
    }

    case SYS_READ: {
        int fd = (int)arg0;
        char *buf = (char *)(uintptr_t)arg1;
        uint64_t count = arg2;
        struct process *p = cur_proc();
        if (!p) return -1;

        /* fd 0 = stdin (keyboard) */
        if (fd == 0) {
            for (uint64_t i = 0; i < count; i++)
                buf[i] = keyboard_getc();
            return (int64_t)count;
        }

        struct fd_entry *fde = process_fd_get(p, fd);
        if (!fde) return -1;

        if (fde->type == 1) {
            /* pipe read - placeholder */
            return 0;
        }

        /* VFS file read */
        if (!fde->node) return -1;
        int n = vfs_read(fde->node, fde->offset, count, buf);
        if (n > 0) fde->offset += n;
        return n;
    }

    case SYS_WRITE: {
        int fd = (int)arg0;
        const char *buf = (const char *)(uintptr_t)arg1;
        uint64_t count = arg2;
        struct process *p = cur_proc();
        if (!p) return -1;

        /* fd 1 = stdout, fd 2 = stderr (both go to serial) */
        if (fd == 1 || fd == 2) {
            for (uint64_t i = 0; i < count; i++)
                printk("%c", buf[i]);
            return (int64_t)count;
        }

        struct fd_entry *fde = process_fd_get(p, fd);
        if (!fde) return -1;

        if (fde->type == 1) {
            /* pipe write - placeholder */
            return (int64_t)count;
        }

        /* VFS file write */
        if (!fde->node) return -1;
        int n = vfs_write(fde->node, fde->offset, count, buf);
        if (n > 0) fde->offset += n;
        return n;
    }

    case SYS_LSEEK: {
        int fd = (int)arg0;
        uint64_t offset = arg1;
        /* whence: 0=SET, 1=CUR, 2=END */
        struct process *p = cur_proc();
        if (!p) return -1;
        struct fd_entry *fde = process_fd_get(p, fd);
        if (!fde) return -1;
        fde->offset = offset;
        return (int64_t)fde->offset;
    }

    case SYS_DUP2: {
        int old_fd = (int)arg0;
        int new_fd = (int)arg1;
        struct process *p = cur_proc();
        if (!p) return -1;
        struct fd_entry *old = process_fd_get(p, old_fd);
        if (!old) return -1;
        if (new_fd < 0 || new_fd >= MAX_FD) return -1;
        p->fds[new_fd] = *old;
        return new_fd;
    }

    /* === Pipe === */

    case SYS_PIPE: {
        int *pipefd = (int *)(uintptr_t)arg0;
        struct process *p = cur_proc();
        if (!p) return -1;

        /* Allocate a pipe buffer in kernel */
        void *buf = pmm_alloc_pages(1);
        if (!buf) return -1;

        int read_fd = process_fd_alloc(p, 1, NULL, buf);
        if (read_fd < 0) { pmm_free_page(buf); return -1; }

        int write_fd = process_fd_alloc(p, 1, NULL, buf);
        if (write_fd < 0) { process_fd_close(p, read_fd); pmm_free_page(buf); return -1; }

        pipefd[0] = read_fd;
        pipefd[1] = write_fd;
        return 0;
    }

    /* === Directory === */

    case SYS_OPENDIR: {
        const char *path = (const char *)(uintptr_t)arg0;
        struct process *p = cur_proc();
        if (!p) return -1;

        struct vfs_node *node = vfs_lookup(path ? path : "/");
        if (!node) return -1;

        return process_fd_alloc(p, 0, node, NULL);
    }

    case SYS_READDIR: {
        int fd = (int)arg0;
        struct dirent *out = (struct dirent *)(uintptr_t)arg1;
        uint32_t index = (uint32_t)arg2;
        struct process *p = cur_proc();
        if (!p) return -1;

        struct fd_entry *fde = process_fd_get(p, fd);
        if (!fde || !fde->node) return -1;

        memset(out, 0, sizeof(*out));
        if (vfs_readdir(fde->node, index, out) < 0) return -1;
        return 0;
    }

    case SYS_CHDIR: {
        const char *path = (const char *)(uintptr_t)arg0;
        struct process *p = cur_proc();
        if (!p) return -1;

        struct vfs_node *node = vfs_lookup(path);
        if (!node) return -1;
        /* Store CWD in process (simplified) */
        return 0;
    }

    case SYS_GETCWD: {
        char *buf = (char *)(uintptr_t)arg0;
        uint64_t size = arg1;
        struct process *p = cur_proc();
        if (!p) return -1;

        /* Simplified: always return "/" */
        if (size < 2) return -1;
        buf[0] = '/';
        buf[1] = '\0';
        return 0;
    }

    /* === Memory === */

    case SYS_MMAP: {
        uint64_t size = arg0;
        uint64_t addr = arg1;
        uint64_t mmap_flags = arg2;
        struct process *proc = cur_proc();
        if (!proc) return -1;
        void *result = vmm_mmap(proc, addr, size, mmap_flags, NULL, 0);
        return result ? (int64_t)(uintptr_t)result : -1;
    }

    case SYS_MUNMAP: {
        struct process *proc = cur_proc();
        if (!proc) return -1;
        return vmm_munmap(proc, arg0, arg1);
    }

    case SYS_BRK: {
        struct process *proc = cur_proc();
        if (!proc) return -1;
        uint64_t new_brk = arg0;
        if (new_brk == 0) return (int64_t)proc->heap_brk;
        if (new_brk < proc->heap_start) return -1;
        if (new_brk - proc->heap_start > 2ULL * 1024 * 1024 * 1024) return -1;
        proc->heap_brk = new_brk;
        return (int64_t)proc->heap_brk;
    }

    /* === Signals === */

    case SYS_SIGNAL: {
        struct process *proc = cur_proc();
        if (arg0 >= NSIG) return -1;
        proc->sig_handlers[arg0] = (void (*)(int))arg1;
        return 0;
    }

    case SYS_KILL: {
        struct process *target = process_get_by_pid(arg0);
        if (!target) return -1;
        extern void process_send_signal(struct process *proc, int signum);
        process_send_signal(target, arg1);
        return 0;
    }

    /* === Kernel log === */

    case SYS_GETLOG: {
        extern size_t get_kernel_log(char *buf, size_t size);
        char *buf = (char *)(uintptr_t)arg0;
        size_t max_len = arg1;
        return (int64_t)get_kernel_log(buf, max_len);
    }

    /* === Graphics (userspace framebuffer access) === */

    case SYS_FB_GET_W:
        return (int64_t)fb_get_width();

    case SYS_FB_GET_H:
        return (int64_t)fb_get_height();

    case SYS_FB_CLEAR:
        fb_clear((uint32_t)arg0);
        return 0;

    case SYS_FB_PUTPX:
        fb_put_pixel((uint32_t)arg0, (uint32_t)arg1, (uint32_t)arg2);
        return 0;

    case SYS_FB_SWAP:
        fb_swap_buffers();
        return 0;

    case SYS_GFX_RECT: {
        extern void gfx_draw_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color);
        gfx_draw_rect((uint32_t)arg0, (uint32_t)arg1, (uint32_t)arg2, (uint32_t)arg3, (uint32_t)(arg3 >> 32));
        return 0;
    }

    case SYS_GFX_STR: {
        extern void gfx_draw_string(uint32_t x, uint32_t y, const char *s, uint32_t color);
        gfx_draw_string((uint32_t)arg0, (uint32_t)arg1, (const char *)(uintptr_t)arg2, (uint32_t)arg3);
        return 0;
    }

    case SYS_MOUSE_POS: {
        extern int mouse_get_x(void);
        extern int mouse_get_y(void);
        int *x = (int *)(uintptr_t)arg0;
        int *y = (int *)(uintptr_t)arg1;
        if (x) *x = mouse_get_x();
        if (y) *y = mouse_get_y();
        return 0;
    }

    case SYS_KBD_NONBLOCK: {
        extern int keyboard_getc_nonblock(void);
        return (int64_t)keyboard_getc_nonblock();
    }

    /* === Networking === */

    case SYS_SOCKET: {
        extern int sock_create(int domain, int type, int protocol);
        return sock_create(arg0, arg1, arg2);
    }

    case SYS_BIND: {
        extern int sock_bind(int fd, uint32_t addr, uint16_t port);
        return sock_bind(arg0, (uint32_t)arg1, (uint16_t)arg2);
    }

    case SYS_LISTEN: {
        extern int sock_listen(int fd, int backlog);
        return sock_listen(arg0, arg1);
    }

    case SYS_ACCEPT: {
        extern int sock_accept(int fd, uint32_t *remote_addr, uint16_t *remote_port);
        return sock_accept(arg0, (uint32_t *)(uintptr_t)arg1, (uint16_t *)(uintptr_t)arg2);
    }

    case SYS_CONNECT: {
        extern int sock_connect(int fd, uint32_t addr, uint16_t port);
        return sock_connect(arg0, (uint32_t)arg1, (uint16_t)arg2);
    }

    case SYS_SEND: {
        extern int sock_send(int fd, const void *buf, size_t len, int flags);
        return sock_send(arg0, (const void *)(uintptr_t)arg1, arg2, arg3);
    }

    case SYS_RECV: {
        extern int sock_recv(int fd, void *buf, size_t len, int flags);
        return sock_recv(arg0, (void *)(uintptr_t)arg1, arg2, arg3);
    }

    case SYS_SOCKCLOSE: {
        extern int sock_close(int fd);
        return sock_close(arg0);
    }

    case SYS_UNAME: {
        /* arg0 = pointer to utsname struct (6 fields of 65 bytes each) */
        char *buf = (char *)(uintptr_t)arg0;
        if (!buf) return -1;
        memset(buf, 0, 390); /* 6 * 65 */
        strcpy(buf + 0, "Aegis64");    /* sysname */
        strcpy(buf + 65, "aegis64");   /* nodename */
        strcpy(buf + 130, "0.1.0");    /* release */
        strcpy(buf + 195, "#1");       /* version */
        strcpy(buf + 260, "x86_64");   /* machine */
        strcpy(buf + 325, "Aegis64 OS"); /* domainname */
        return 0;
    }

    case SYS_MEMINFO: {
        /* arg0 = pointer to meminfo struct */
        struct { uint64_t total; uint64_t free; uint64_t used; } *info =
            (void *)(uintptr_t)arg0;
        if (!info) return -1;
        const struct pmm_state *st = pmm_get_state();
        info->total = st->total_ram_bytes;
        info->free = st->free_pages * 4096;
        info->used = info->total - info->free;
        return 0;
    }

    case SYS_PS: {
        /* arg0 = pointer to ps_entry array, arg1 = max entries */
        struct { uint32_t pid; char name[32]; int state; } *entries =
            (void *)(uintptr_t)arg0;
        int max = (int)arg1;
        if (!entries || max <= 0) return -1;
        int count = 0;
        struct process *p = process_get_list();
        while (p && count < max) {
            entries[count].pid = p->pid;
            strncpy(entries[count].name, p->name, 31);
            entries[count].name[31] = '\0';
            entries[count].state = p->state;
            count++;
            p = p->next;
        }
        return count;
    }

    case SYS_REBOOT: {
        /* arg0 = 0 for reboot, 1 for shutdown */
        if (arg0 == 1) {
            printk("SYS_REBOOT: shutdown requested\n");
            /* ACPI shutdown: write to PM1a control block */
            /* For now just halt */
        } else {
            printk("SYS_REBOOT: reboot requested\n");
            /* Triple-fault to reboot */
            __asm__ volatile (
                "lidt (%%rax)\n"
                "int $3\n"
                :
                : "a"(0)
            );
        }
        for (;;) __asm__ volatile ("cli; hlt");
        return 0;
    }

    default:
        printk("syscall: unknown nr=%lu arg0=%lu\n", (unsigned long)nr, (unsigned long)arg0);
        return -1;
    }
}
