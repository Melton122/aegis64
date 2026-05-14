BITS 64

section .text

global kernel_stack_enter
kernel_stack_enter:
    mov rax, rdi
    mov rdi, rsi
    mov rsi, rdx
    mov rsp, rcx
    and rsp, -16
    call rax

.halt:
    cli
    hlt
    jmp .halt
