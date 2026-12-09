; smp_trampoline.asm
; This code is copied to 0x8000 and executed by APs when they wake up.
;
; Layout (must match C offsets in smp.c):
;   offset  0- 3: pml4_ptr   (uint32_t)  -- C writes at +8
;   offset  4- 7: reserved
;   offset  8-15: ap_stack_ptr (uint64_t) -- C writes at +16
;   offset 16-23: ap_entry_ptr (uint64_t) -- C writes at +24
;   offset 24-31: padding
;   offset 32+:   executable trampoline code

[bits 16]
[org 0x8000]
DEFAULT ABS

; === Parameter block (offsets 0-31) - C writes here ===
    dd 0                    ; offset  0- 3: unused (C writes pml4 at +8)
    dd 0                    ; offset  4- 7: unused
pml4_ptr:
    dd 0                    ; offset  8-11: PML4 physical address
    dd 0                    ; offset 12-15: padding
ap_stack_ptr:
    dq 0                    ; offset 16-23: AP stack pointer
ap_entry_ptr:
    dq 0                    ; offset 24-31: AP entry function

; === Executable trampoline code (offset 32+) ===
real_start:
    cli
    cld

    ; Set up segments
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax

    ; Load 32-bit GDT
    lgdt [gdt32_ptr]

    ; Enable protected mode
    mov eax, cr0
    or eax, 1
    mov cr0, eax

    ; Jump to 32-bit code
    jmp 0x08:trampoline32

[bits 32]
trampoline32:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax

    ; Enable PAE
    mov eax, cr4
    or eax, 1 << 5
    mov cr4, eax

    ; Set up PML4 (passed from C)
    mov eax, [pml4_ptr]
    mov cr3, eax

    ; Enable Long Mode in EFER MSR
    mov ecx, 0xC0000080
    rdmsr
    or eax, 1 << 8
    wrmsr

    ; Enable Paging and Protected Mode
    mov eax, cr0
    or eax, 1 << 31
    mov cr0, eax

    ; Jump to 64-bit code
    lgdt [gdt64_ptr]
    jmp 0x08:trampoline64

[bits 64]
trampoline64:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    ; Set up stack for this AP (passed from C)
    mov rsp, [ap_stack_ptr]

    ; Jump to C code
    mov rax, [ap_entry_ptr]
    jmp rax

align 16
gdt32:
    dq 0x0000000000000000 ; null
    dq 0x00cf9a000000ffff ; code 32
    dq 0x00cf92000000ffff ; data 32
gdt32_ptr:
    dw $-gdt32-1
    dd gdt32

align 16
gdt64:
    dq 0x0000000000000000 ; null
    dq 0x00af9a000000ffff ; code 64
    dq 0x00af92000000ffff ; data 64
gdt64_ptr:
    dw $-gdt64-1
    dq gdt64
