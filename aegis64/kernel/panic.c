#include <kernel/panic.h>
#include <kernel/printk.h>
#include <kernel/process.h>
#include <sched/thread.h>
#include <arch/x86_64/apic.h>
#include <arch/x86_64/tss.h>

#include <stdarg.h>

static void panic_draw_line(int len)
{
    serial_write("+");
    for (int i = 0; i < len; i++) serial_write("-");
    serial_write("+\n");
}

static void panic_draw_box(const char *title, int inner_width)
{
    int title_len = 0;
    for (const char *p = title; *p; p++) title_len++;

    serial_write("+-- ");
    serial_write(title);
    serial_write(" ");
    for (int i = title_len + 4; i < inner_width; i++) serial_write("-");
    serial_write("+\n");
}

__attribute__((noreturn)) void panic(const char *fmt, ...)
{
    /* Disable interrupts */
    __asm__ volatile ("cli");

    /* Capture registers from caller */
    uint64_t rip, rbp, rsp;
    __asm__ volatile ("lea (%%rip), %0" : "=r"(rip));
    __asm__ volatile ("mov %%rbp, %0" : "=r"(rbp));
    __asm__ volatile ("mov %%rsp, %0" : "=r"(rsp));

    serial_write("\n");
    panic_draw_line(60);
    serial_write("|           KERNEL PANIC                    |\n");
    panic_draw_line(60);

    /* Reason */
    serial_write("| Reason:  ");
    va_list ap;
    va_start(ap, fmt);
    char tmp[256];
    int pos = 0;
    for (const char *p = fmt; *p && pos < 240; p++) {
        if (*p == '%' && p[1] == 's') {
            p++;
            const char *s = va_arg(ap, const char *);
            while (*s && pos < 240) tmp[pos++] = *s++;
        } else if (*p == '%' && p[1] == 'd') {
            p++;
            int n = va_arg(ap, int);
            if (n < 0) { tmp[pos++] = '-'; n = -n; }
            char num[12];
            int ni = 0;
            if (n == 0) { num[ni++] = '0'; }
            else { while (n) { num[ni++] = '0' + n % 10; n /= 10; } }
            while (ni && pos < 240) tmp[pos++] = num[--ni];
        } else {
            tmp[pos++] = *p;
        }
    }
    va_end(ap);
    tmp[pos] = '\0';
    serial_write(tmp);
    /* Pad to box width */
    for (int i = pos; i < 48; i++) serial_write(" ");
    serial_write("|\n");

    panic_draw_line(60);

    /* CPU */
    serial_write("| CPU:     ");
    int cpu = apic_get_id();
    char num[12];
    int ni = 0;
    if (cpu == 0) { num[ni++] = '0'; }
    else { while (cpu) { num[ni++] = '0' + cpu % 10; cpu /= 10; } }
    while (ni) serial_write((const char[]){num[--ni], 0});
    for (int i = ni; i < 48; i++) serial_write(" ");
    serial_write("|\n");

    /* Process */
    serial_write("| Process: ");
    struct process *proc = process_current();
    if (proc) {
        serial_write(proc->name);
        serial_write(" (PID ");
        int pid = proc->pid;
        char pnum[12];
        int pi = 0;
        if (pid == 0) { pnum[pi++] = '0'; }
        else { while (pid) { pnum[pi++] = '0' + pid % 10; pid /= 10; } }
        while (pi) serial_write((const char[]){pnum[--pi], 0});
        serial_write(")");
    } else {
        serial_write("(kernel)");
    }
    /* Pad */
    serial_write("\n");

    panic_draw_line(60);

    /* Registers */
    serial_write("| Registers:\n");
    serial_write("|   RIP: 0x");
    print_hex64(rip);
    serial_write("\n");
    serial_write("|   RBP: 0x");
    print_hex64(rbp);
    serial_write("\n");
    serial_write("|   RSP: 0x");
    print_hex64(rsp);
    serial_write("\n");

    panic_draw_line(60);

    /* Stack trace hint */
    serial_write("| Stack trace (unwinding from RBP):\n");
    uint64_t *frame = (uint64_t *)rbp;
    for (int i = 0; i < 16 && frame; i++) {
        serial_write("|   [");
        int idx = i;
        char inum[4];
        int ii = 0;
        if (idx == 0) { inum[ii++] = '0'; }
        else { while (idx) { inum[ii++] = '0' + idx % 10; idx /= 10; } }
        while (ii) serial_write((const char[]){inum[--ii], 0});
        serial_write("] 0x");
        if (frame[1]) print_hex64(frame[1]);
        else serial_write("0000000000000000");
        serial_write("\n");
        uint64_t *next = (uint64_t *)frame[0];
        if (next <= frame) break; /* Sanity check */
        frame = next;
    }

    panic_draw_line(60);
    serial_write("| System halted. Reset to continue.\n");
    panic_draw_line(60);

    for (;;) {
        __asm__ volatile ("cli; hlt");
    }
}

/* Helper to print 64-bit hex value */
void print_hex64(uint64_t value)
{
    const char *hex = "0123456789abcdef";
    char buf[16];
    for (int i = 15; i >= 0; i--) {
        buf[i] = hex[value & 0xF];
        value >>= 4;
    }
    for (int i = 0; i < 16; i++)
        serial_putc(buf[i]);
}
