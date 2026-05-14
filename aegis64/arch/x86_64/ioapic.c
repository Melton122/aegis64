#include <acpi/acpi.h>
#include <arch/x86_64/ioapic.h>
#include <kernel/layout.h>
#include <kernel/printk.h>

#define IOREGSEL 0x00
#define IOWIN    0x10

#define IOAPIC_ID    0x00
#define IOAPIC_VER   0x01
#define IOAPIC_ARB   0x02
#define IOAPIC_REDTBL(n) (0x10 + 2 * (n))

static void *ioapic_base;

static uint32_t ioapic_read(uint8_t reg)
{
    *(volatile uint32_t *)((uintptr_t)ioapic_base + IOREGSEL) = reg;
    return *(volatile uint32_t *)((uintptr_t)ioapic_base + IOWIN);
}

static void ioapic_write(uint8_t reg, uint32_t val)
{
    *(volatile uint32_t *)((uintptr_t)ioapic_base + IOREGSEL) = reg;
    *(volatile uint32_t *)((uintptr_t)ioapic_base + IOWIN) = val;
}

void ioapic_init(void)
{
    uintptr_t phys = acpi_get_io_apic_phys();
    if (!phys) {
        printk("ioapic: no I/O APIC found in ACPI tables\n");
        return;
    }

    ioapic_base = (void *)(PHYS_DIRECT_MAP_BASE + phys);
    uint32_t ver = ioapic_read(IOAPIC_VER);
    uint32_t count = ((ver >> 16) & 0xFF) + 1;

    printk("ioapic: version %u, %u redirection entries\n", ver & 0xFF, count);

    /* Mask all entries by default */
    for (uint32_t i = 0; i < count; i++) {
        ioapic_write(IOAPIC_REDTBL(i), 0x00010000); /* Interrupt mask set */
        ioapic_write(IOAPIC_REDTBL(i) + 1, 0);
    }
}

void ioapic_set_redirection(uint32_t gsi, uint8_t vector, uint8_t apic_id)
{
    uint32_t low = vector; /* Fixed delivery, physical mode, high active, edge trigger */
    uint32_t high = (uint32_t)apic_id << 24;

    ioapic_write(IOAPIC_REDTBL(gsi), low);
    ioapic_write(IOAPIC_REDTBL(gsi) + 1, high);
}
