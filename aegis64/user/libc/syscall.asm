BITS 64

section .text

; int64_t syscall0(uint64_t nr);
global syscall0
syscall0:
    mov rax, rdi    ; nr
    syscall
    ret

; int64_t syscall1(uint64_t nr, uint64_t arg0);
global syscall1
syscall1:
    mov rax, rdi    ; nr
    mov rdi, rsi    ; arg0
    syscall
    ret

; int64_t syscall2(uint64_t nr, uint64_t arg0, uint64_t arg1);
global syscall2
syscall2:
    mov rax, rdi    ; nr
    mov rdi, rsi    ; arg0
    mov rsi, rdx    ; arg1
    syscall
    ret

; int64_t syscall3(uint64_t nr, uint64_t arg0, uint64_t arg1, uint64_t arg2);
global syscall3
syscall3:
    mov rax, rdi    ; nr
    mov rdi, rsi    ; arg0
    mov rsi, rdx    ; arg1
    mov rdx, rcx    ; arg2
    syscall
    ret

; int64_t syscall4(uint64_t nr, uint64_t arg0, uint64_t arg1, uint64_t arg2, uint64_t arg3);
global syscall4
syscall4:
    mov rax, rdi    ; nr
    mov rdi, rsi    ; arg0
    mov rsi, rdx    ; arg1
    mov rdx, rcx    ; arg2
    mov r10, r8     ; arg3 (SysV 5th arg is r8, syscall 4th arg is r10)
    syscall
    ret
