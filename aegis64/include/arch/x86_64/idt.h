#ifndef AEGIS64_ARCH_X86_64_IDT_H
#define AEGIS64_ARCH_X86_64_IDT_H

#include <kernel/types.h>

#define IDT_ENTRIES 256
#define IST_DOUBLE_FAULT 1
#define IST_NMI          2
#define IST_MCE          3

struct exception_frame {
    uint64_t rax, rbx, rcx, rdx, rbp, rsi, rdi;
    uint64_t r8, r9, r10, r11, r12, r13, r14, r15;
    uint64_t vector;
    uint64_t error_code;
    uint64_t rip;
    uint64_t cs;
    uint64_t rflags;
    uint64_t rsp;
    uint64_t ss;
} __attribute__((packed));

void idt_init(void);
void interrupt_dispatch(struct exception_frame *frame);

typedef void (*irq_handler_t)(void);
void idt_register_irq_handler(uint8_t vector, irq_handler_t handler);

#endif
