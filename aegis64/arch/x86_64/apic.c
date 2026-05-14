#include <arch/x86_64/apic.h>
#include <arch/x86_64/pic.h>
#include <acpi/acpi.h>
#include <kernel/layout.h>
#include <kernel/printk.h>

#define APIC_ID         0x20
#define APIC_VERSION    0x30
#define APIC_TPR        0x80
#define APIC_EOI        0xB0
#define APIC_SIVR       0xF0
#define APIC_ICR_LOW    0x300
#define APIC_ICR_HIGH   0x310

static volatile uint32_t *apic_regs;

static inline void apic_write(uint32_t reg, uint32_t val)
{
    apic_regs[reg / 4] = val;
}

static inline uint32_t apic_read(uint32_t reg)
{
    return apic_regs[reg / 4];
}

void apic_eoi(void)
{
    apic_write(APIC_EOI, 0);
}

void apic_init(void)
{
    uintptr_t phys = acpi_get_local_apic_phys();
    if (!phys) {
        printk("apic: MADT not found, assuming default APIC address 0xFEE00000\n");
        phys = 0xFEE00000;
    }

    apic_regs = (volatile uint32_t *)(PHYS_DIRECT_MAP_BASE + phys);

    pic_mask_all();

    apic_write(APIC_SIVR, 0x1FF);

    printk("apic: initialized at physical %p (ID %u, version %u)\n", 
           (void *)phys, apic_read(APIC_ID) >> 24, apic_read(APIC_VERSION) & 0xFF);
}

void apic_send_ipi(uint8_t lapic_id, uint32_t val)
{
    apic_write(APIC_ICR_HIGH, (uint32_t)lapic_id << 24);
    apic_write(APIC_ICR_LOW, val);
    
    while (apic_read(APIC_ICR_LOW) & (1 << 12)) {
        __asm__ volatile ("pause");
    }
}

uint8_t apic_get_id(void)
{
    return (uint8_t)(apic_read(APIC_ID) >> 24);
}

