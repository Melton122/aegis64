; smp_trampoline_bin.asm
section .rodata

global smp_trampoline_bin_start
global smp_trampoline_bin_end

smp_trampoline_bin_start:
    incbin "arch/x86_64/smp_trampoline.bin"
smp_trampoline_bin_end:
