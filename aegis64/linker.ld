ENTRY(_start)

KERNEL_BASE = 0xFFFF800000000000;
BOOT_LMA = 0x00100000;
KERNEL_TEXT_VMA = 0xFFFF800000200000;

SECTIONS
{
    . = BOOT_LMA;

    .multiboot ALIGN(8) :
    {
        KEEP(*(.multiboot))
    }

    .boot.text ALIGN(4K) :
    {
        *(.boot.text)
    }

    .boot.rodata ALIGN(4K) :
    {
        *(.boot.rodata)
    }

    .boot.data ALIGN(4K) :
    {
        *(.boot.data)
    }

    .boot.bss ALIGN(4K) :
    {
        *(.boot.bss)
    }

    . = KERNEL_TEXT_VMA;

    .text ALIGN(2M) : AT(ADDR(.text) - KERNEL_BASE)
    {
        *(.text .text.*)
    }

    .rodata ALIGN(4K) : AT(ADDR(.rodata) - KERNEL_BASE)
    {
        *(.rodata .rodata.*)
    }

    .data ALIGN(4K) : AT(ADDR(.data) - KERNEL_BASE)
    {
        *(.data .data.*)
    }

    .bss ALIGN(4K) : AT(ADDR(.bss) - KERNEL_BASE)
    {
        *(COMMON)
        *(.bss .bss.*)
        *(.lbss .lbss.*)
    }

    kernel_end = .;
}
