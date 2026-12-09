#include <arch/x86_64/apic.h>
#include <arch/x86_64/gdt.h>
#include <arch/x86_64/idt.h>
#include <arch/x86_64/pic.h>
#include <drivers/keyboard.h>
#include <kernel/panic.h>
#include <kernel/printk.h>
#include <kernel/types.h>
#include <lib/string.h>
#include <mm/vmm.h>
#include <sched/sched.h>
#include <time/timer.h>

struct idt_gate {
    uint16_t offset_low;
    uint16_t segment;
    uint8_t ist;
    uint8_t type_attr;
    uint16_t offset_mid;
    uint32_t offset_high;
    uint32_t reserved;
} __attribute__((packed));

struct idt_ptr {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed));

static struct idt_gate idt[IDT_ENTRIES];
static struct idt_ptr idt_desc;

typedef void (*irq_handler_t)(void);
static irq_handler_t irq_handlers[256];

void idt_register_irq_handler(uint8_t vector, irq_handler_t handler)
{
    irq_handlers[vector] = handler;
}

extern void isr0(void);
extern void isr1(void);
extern void isr2(void);
extern void isr3(void);
extern void isr4(void);
extern void isr5(void);
extern void isr6(void);
extern void isr7(void);
extern void isr8(void);
extern void isr9(void);
extern void isr10(void);
extern void isr11(void);
extern void isr12(void);
extern void isr13(void);
extern void isr14(void);
extern void isr15(void);
extern void isr16(void);
extern void isr17(void);
extern void isr18(void);
extern void isr19(void);
extern void isr20(void);
extern void isr21(void);
extern void isr22(void);
extern void isr23(void);
extern void isr24(void);
extern void isr25(void);
extern void isr26(void);
extern void isr27(void);
extern void isr28(void);
extern void isr29(void);
extern void isr30(void);
extern void isr31(void);
extern void isr32(void);
extern void isr33(void);

static const char *exception_name(uint64_t vector)
{
    static const char *names[] = {
        "#DE divide error", "#DB debug", "NMI", "#BP breakpoint",
        "#OF overflow", "#BR bound range", "#UD invalid opcode",
        "#NM device not available", "#DF double fault",
        "coprocessor segment overrun", "#TS invalid tss",
        "#NP segment not present", "#SS stack fault",
        "#GP general protection", "#PF page fault",
        "reserved", "#MF x87 floating point", "#AC alignment check",
        "#MC machine check", "#XM simd floating point",
        "#VE virtualization", "#CP control protection",
    };

    if (vector < sizeof(names) / sizeof(names[0]))
        return names[vector];
    return "reserved exception";
}

static void set_gate(uint8_t vector, void (*handler)(void), uint8_t ist)
{
    uint64_t addr = (uint64_t)(uintptr_t)handler;

    idt[vector].offset_low = addr & 0xFFFF;
    idt[vector].segment = GDT_KERNEL_CODE;
    idt[vector].ist = ist & 0x7;
    idt[vector].type_attr = 0x8E;
    idt[vector].offset_mid = (addr >> 16) & 0xFFFF;
    idt[vector].offset_high = (addr >> 32) & 0xFFFFFFFF;
    idt[vector].reserved = 0;
}

/* FIXED: Timer handler that properly handles EOI after potential context switch */
static void timer_irq_handler(void) {
    timer_tick();
    sched_tick();
}

void idt_init(void)
{
    memset(idt, 0, sizeof(idt));

    set_gate(0, isr0, 0);
    set_gate(1, isr1, 0);
    set_gate(2, isr2, IST_NMI);
    set_gate(3, isr3, 0);
    set_gate(4, isr4, 0);
    set_gate(5, isr5, 0);
    set_gate(6, isr6, 0);
    set_gate(7, isr7, 0);
    set_gate(8, isr8, IST_DOUBLE_FAULT);
    set_gate(9, isr9, 0);
    set_gate(10, isr10, 0);
    set_gate(11, isr11, 0);
    set_gate(12, isr12, 0);
    set_gate(13, isr13, 0);
    set_gate(14, isr14, 0);
    set_gate(15, isr15, 0);
    set_gate(16, isr16, 0);
    set_gate(17, isr17, 0);
    set_gate(18, isr18, IST_MCE);
    set_gate(19, isr19, 0);
    set_gate(20, isr20, 0);
    set_gate(21, isr21, 0);
    set_gate(22, isr22, 0);
    set_gate(23, isr23, 0);
    set_gate(24, isr24, 0);
    set_gate(25, isr25, 0);
    set_gate(26, isr26, 0);
    set_gate(27, isr27, 0);
    set_gate(28, isr28, 0);
    set_gate(29, isr29, 0);
    set_gate(30, isr30, 0);
    set_gate(31, isr31, 0);
    set_gate(32, isr32, 0);
    set_gate(33, isr33, 0);

    /* High vectors for IPIs */
    extern void isr240(void);
    set_gate(240, isr240, 0);

    idt_desc.limit = sizeof(idt) - 1;
    idt_desc.base = (uint64_t)(uintptr_t)idt;
    __asm__ volatile ("lidt %0" : : "m"(idt_desc) : "memory");

    idt_register_irq_handler(32, timer_irq_handler);
    idt_register_irq_handler(33, keyboard_handler);

    /* Register TLB shootdown IPI handler */
    extern void tlb_ipi_handler(void);
    idt_register_irq_handler(240, tlb_ipi_handler);

    printk("idt: loaded exception and irq gates\n");
}

static uint64_t read_cr2(void)
{
    uint64_t value;
    __asm__ volatile ("mov %%cr2, %0" : "=r"(value));
    return value;
}

static void dump_exception_frame(struct exception_frame *f)
{
    printk("exception: vector=%lu %s error=%p rip=%p cs=%p rflags=%p\n",
           (unsigned long)f->vector,
           exception_name(f->vector),
           (void *)(uintptr_t)f->error_code,
           (void *)(uintptr_t)f->rip,
           (void *)(uintptr_t)f->cs,
           (void *)(uintptr_t)f->rflags);
    printk("regs: rax=%p rbx=%p rcx=%p rdx=%p rbp=%p\n",
           (void *)(uintptr_t)f->rax,
           (void *)(uintptr_t)f->rbx,
           (void *)(uintptr_t)f->rcx,
           (void *)(uintptr_t)f->rdx,
           (void *)(uintptr_t)f->rbp);
    printk("regs: rsi=%p rdi=%p r8=%p r9=%p r10=%p r11=%p\n",
           (void *)(uintptr_t)f->rsi,
           (void *)(uintptr_t)f->rdi,
           (void *)(uintptr_t)f->r8,
           (void *)(uintptr_t)f->r9,
           (void *)(uintptr_t)f->r10,
           (void *)(uintptr_t)f->r11);
    printk("regs: r12=%p r13=%p r14=%p r15=%p\n",
           (void *)(uintptr_t)f->r12,
           (void *)(uintptr_t)f->r13,
           (void *)(uintptr_t)f->r14,
           (void *)(uintptr_t)f->r15);
}

static void handle_page_fault(struct exception_frame *f)
{
    uint64_t cr2 = read_cr2();
    uint64_t err = f->error_code;

    if (vmm_handle_page_fault(cr2, err) == 0) {
        return;
    }

    printk("page fault: addr=%p present=%lu write=%lu user=%lu rsvd=%lu fetch=%lu\n",
           (void *)(uintptr_t)cr2,
           (unsigned long)(err & 1),
           (unsigned long)((err >> 1) & 1),
           (unsigned long)((err >> 2) & 1),
           (unsigned long)((err >> 3) & 1),
           (unsigned long)((err >> 4) & 1));
    dump_exception_frame(f);
    panic("page fault");
}

/* FIXED: interrupt_dispatch — proper flow for exceptions vs IRQs */
void interrupt_dispatch(struct exception_frame *frame)
{
    /* Handle exceptions first (vectors 0-31) */
    if (frame->vector < 32) {
        if (frame->vector == 14) {
            handle_page_fault(frame);
            return; /* If vmm_handle_page_fault succeeded, we return here */
        }
        dump_exception_frame(frame);
        panic("unhandled exception");
        return;
    }

    /* Handle IRQs (vectors >= 32) */
    if (irq_handlers[frame->vector]) {
        irq_handlers[frame->vector]();
        /* FIXED: EOI sent AFTER handler completes */
        apic_eoi();
        return;
    }

    /* Unhandled IRQ — still send EOI to unblock APIC */
    printk("idt: unhandled IRQ vector %lu\n", (unsigned long)frame->vector);
    apic_eoi();
}