BITS 64

section .text

; void enter_user_mode(uint64_t rip, uint64_t rsp)
global enter_user_mode
enter_user_mode:
    ; RDI = RIP, RSI = RSP
    
    ; Setup the stack for iretq
    ; [rsp + 0] = SS   (0x1B = User Data Selector | 3)
    ; [rsp + 8] = RSP
    ; [rsp + 16] = RFLAGS (0x202 = Interrupts enabled)
    ; [rsp + 24] = CS   (0x23 = User Code Selector | 3)
    ; [rsp + 32] = RIP
    
    mov rax, 0x1B ; User Data
    push rax      ; SS
    push rsi      ; RSP
    push 0x202    ; RFLAGS
    mov rax, 0x23 ; User Code
    push rax      ; CS
    push rdi      ; RIP
    
    iretq
