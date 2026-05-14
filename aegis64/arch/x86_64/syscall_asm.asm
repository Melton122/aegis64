BITS 64

; SYSCALL entry point.
;
; On SYSCALL entry:
;   RCX = user RIP (saved by CPU)
;   R11 = user RFLAGS (saved by CPU)
;   RAX = syscall number
;   RDI = arg0, RSI = arg1, RDX = arg2, R10 = arg3
;
; We switch to the kernel stack (from TSS RSP0), call the C handler,
; then SYSRET back to userspace.

extern syscall_handler
extern tss_get_bsp

section .text

global syscall_entry
syscall_entry:
    ; Swap to kernel stack.
    ; We need to save the user RSP (currently in RSP) first.
    ; Use SWAPGS to access per-CPU data — for now, just use TSS RSP0.
    swapgs

    ; Save user RSP into R15 temporarily (R15 is callee-saved)
    mov r15, rsp

    ; Load kernel stack from GS:0 (we store RSP0 there)
    mov rsp, [gs:4]   ; TSS.RSP0 is at offset 4 in the TSS

    ; Build a syscall frame on the kernel stack
    push r15           ; user RSP
    push r11           ; user RFLAGS
    push rcx           ; user RIP

    ; Save callee-saved registers
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15

    ; Set up args for syscall_handler(nr, arg0, arg1, arg2, arg3)
    ; RAX = nr, RDI = arg0, RSI = arg1, RDX = arg2, R10 = arg3
    mov r8, r10        ; arg3 -> r8 (5th arg in SysV ABI)
    mov rcx, rdx       ; arg2 -> rcx (4th arg)
    mov rdx, rsi       ; arg1 -> rdx (3rd arg)
    mov rsi, rdi       ; arg0 -> rsi (2nd arg)
    mov rdi, rax       ; nr -> rdi (1st arg)

    ; Align stack to 16 bytes for the C ABI
    and rsp, ~0xF

    call syscall_handler

    ; RAX now has the return value

    ; Restore callee-saved registers from our saved frame
    ; We need to find them — they're at the base of what we pushed.
    ; Since we aligned the stack, we need to restore from the saved area.
    ; Actually, let's be smarter: restore from the frame we built.
    ; The simplest approach: after call, reload from saved user context.

    ; Pop callee-saved regs
    ; (We aligned RSP, so we need to go back to the frame.)
    ; Instead, let's just restore from the saved values directly.

    ; Restore user RIP, RFLAGS, RSP from the stack frame
    ; Our frame (from top, before alignment):
    ;   r15, r14, r13, r12, rbp, rbx, user_rip (rcx), user_rflags (r11), user_rsp

    ; Simplification: re-derive from saved values.
    ; After the call, RAX = return value. We need:
    ;   RCX = user RIP, R11 = user RFLAGS, RSP = user RSP.

    ; Find our frame. We pushed 9 qwords before alignment.
    ; Just restore from the known kernel stack base.
    ; Actually, the easiest reliable approach for now:

    ; We stored user RCX (RIP), R11 (RFLAGS), R15 (RSP) early on.
    ; Let's use a fixed approach: set RSP back to after our pushes.
    ; After push r15 (last push before callee-saves), we had 9 pushes total.

    ; Re-read the frame: The kernel stack started at TSS.RSP0.
    ; We pushed: user_rsp, user_rflags, user_rip, rbx, rbp, r12, r13, r14, r15
    ; = 9 * 8 = 72 bytes below TSS.RSP0.

    mov rsp, [gs:4]       ; reload kernel stack top
    sub rsp, 72           ; point to our frame

    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    pop rcx               ; user RIP
    pop r11               ; user RFLAGS
    pop rsp               ; user RSP (restores user stack!)

    swapgs
    o64 sysret
