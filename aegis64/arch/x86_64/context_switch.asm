BITS 64

; void context_switch(struct thread_context *old, struct thread_context *new)
;
; Saves callee-saved registers into 'old', restores them from 'new',
; and returns into the new thread's execution flow.
;
; struct thread_context layout (8 bytes each):
;   offset 0:  rbx
;   offset 8:  rbp
;   offset 16: r12
;   offset 24: r13
;   offset 32: r14
;   offset 40: r15
;   offset 48: rsp
;   offset 56: rip
;   offset 64: rflags

section .text

global context_switch
context_switch:
    ; Save old context (rdi = old)
    mov [rdi + 0],  rbx
    mov [rdi + 8],  rbp
    mov [rdi + 16], r12
    mov [rdi + 24], r13
    mov [rdi + 32], r14
    mov [rdi + 40], r15
    mov [rdi + 48], rsp

    ; Save RFLAGS
    pushfq
    pop rax
    mov [rdi + 64], rax

    ; Save return address as RIP
    lea rax, [rel .return]
    mov [rdi + 56], rax

    ; Restore new context (rsi = new)
    mov rbx, [rsi + 0]
    mov rbp, [rsi + 8]
    mov r12, [rsi + 16]
    mov r13, [rsi + 24]
    mov r14, [rsi + 32]
    mov r15, [rsi + 40]
    mov rsp, [rsi + 48]

    ; Restore RFLAGS
    mov rax, [rsi + 64]
    push rax
    popfq

    ; Jump to new thread's saved RIP
    jmp [rsi + 56]

.return:
    ret
