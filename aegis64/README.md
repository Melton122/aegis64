# Aegis64

Aegis64 is a 64-bit x86 monolithic kernel targeting Multiboot2 first, with UEFI support planned as the second boot path.

Current state: Phase 0 bootstrap.

Implemented now:

- Multiboot2 entry and long-mode transition
- Higher-half C kernel entry
- BSP kernel stack switch away from the boot stack
- Serial `printk`
- Multiboot2 tag and memory map parsing
- Early physical page bitmap
- Buddy-backed physical allocation through `pmm_alloc_pages(order)`
- Permanent kernel page tables with direct-map coverage
- GDT/TSS/IDT exception scaffolding
- Page-fault panic diagnostics with register dumps
- ACPI MADT discovery
- Local APIC enablement and calibrated APIC timer ticks

## Build

Required tools:

- `x86_64-elf-gcc`
- `x86_64-elf-ld`
- `nasm`
- `grub-mkrescue`
- `qemu-system-x86_64`

```sh
make
make iso
make run
```

Expected serial output starts with:

```text
Aegis64 entering higher-half kernel
stack: bsp kernel stack=...
pmm: regions=...
vmm: cr3=...
idt: loaded exception and irq gates
acpi: found ...
apic: periodic timer started ...
phase1: memory, exceptions, and timer irq online
```

## Layout

The low trampoline is loaded at physical `0x00100000`.
The C kernel is linked at `0xFFFF800000200000`, loaded at physical `0x00200000`, and reached through the higher-half PML4 slot 256.
The early boot page tables identity-map the first 1GB and map the same physical range at `0xFFFF800000000000`.
