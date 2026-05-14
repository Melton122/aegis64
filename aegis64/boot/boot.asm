BITS 32

MB2_MAGIC        equ 0xE85250D6
MB2_ARCH_I386    equ 0
MB2_HEADER_LEN   equ mb2_header_end - mb2_header
MB2_CHECKSUM     equ -(MB2_MAGIC + MB2_ARCH_I386 + MB2_HEADER_LEN)

KERNEL_VMA       equ 0xFFFF800000000000

PTE_PRESENT      equ 1 << 0
PTE_WRITABLE     equ 1 << 1
PTE_HUGE         equ 1 << 7

section .multiboot
align 8
mb2_header:
    dd MB2_MAGIC
    dd MB2_ARCH_I386
    dd MB2_HEADER_LEN
    dd MB2_CHECKSUM
    dw 0
    dw 0
    dd 8
mb2_header_end:

section .boot.bss nobits
align 4096
pml4:
    resq 512
pdpt_low:
    resq 512
pd_low:
    resq 512
pdpt_high:
    resq 512
pd_high:
    resq 512
boot_stack:
    resb 16384
boot_stack_top:

section .boot.text
global _start
extern kernel_main

_start:
    cli
    mov [mb_magic], eax
    mov [mb_info], ebx
    mov esp, boot_stack_top

    call setup_page_tables
    call enable_long_mode

    lgdt [gdt64_ptr]
    jmp 0x08:long_mode_entry

setup_page_tables:
    mov edi, pml4
    xor eax, eax
    mov ecx, (512 * 5 * 8) / 4
    rep stosd

    mov eax, pdpt_low
    or eax, PTE_PRESENT | PTE_WRITABLE
    mov [pml4 + 0 * 8], eax

    mov eax, pdpt_high
    or eax, PTE_PRESENT | PTE_WRITABLE
    mov [pml4 + 256 * 8], eax

    mov eax, pd_low
    or eax, PTE_PRESENT | PTE_WRITABLE
    mov [pdpt_low], eax

    mov eax, pd_high
    or eax, PTE_PRESENT | PTE_WRITABLE
    mov [pdpt_high], eax

    xor ecx, ecx
.map_low:
    mov eax, ecx
    shl eax, 21
    or eax, PTE_PRESENT | PTE_WRITABLE | PTE_HUGE
    mov [pd_low + ecx * 8], eax
    mov [pd_high + ecx * 8], eax
    inc ecx
    cmp ecx, 512
    jne .map_low

    mov eax, pml4
    mov cr3, eax
    ret

enable_long_mode:
    mov eax, cr4
    or eax, 1 << 5
    mov cr4, eax

    mov ecx, 0xC0000080
    rdmsr
    or eax, 1 << 8
    wrmsr

    mov eax, cr0
    or eax, (1 << 31) | (1 << 0)
    mov cr0, eax
    ret

BITS 64
DEFAULT ABS
long_mode_entry:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax

    mov rsp, boot_stack_top
    mov edi, [mb_magic]
    mov esi, [mb_info]
    movabs rax, KERNEL_VMA
    add rsi, rax
    movabs rax, kernel_main
    call rax

.halt:
    hlt
    jmp .halt

section .boot.rodata
align 8
gdt64:
    dq 0
    dq 0x00AF9A000000FFFF
    dq 0x00AF92000000FFFF
gdt64_ptr:
    dw gdt64_ptr - gdt64 - 1
    dq gdt64

section .boot.data
align 4
mb_magic:
    dd 0
mb_info:
    dd 0
