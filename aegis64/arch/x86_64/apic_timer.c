#include <arch/x86_64/apic.h>
#include <arch/x86_64/io.h>
#include <kernel/layout.h>
#include <kernel/printk.h>
#include <time/timer.h>

#define APIC_TIMER_LVT     0x320
#define APIC_TIMER_ICR     0x380
#define APIC_TIMER_CCR     0x390
#define APIC_TIMER_DCR     0x3E0

static volatile uint32_t *apic_regs;

static inline void apic_write(uint32_t reg, uint32_t val)
{
    apic_regs[reg / 4] = val;
}

static inline uint32_t apic_read(uint32_t reg)
{
    return apic_regs[reg / 4];
}

static void pit_wait_10ms(void)
{
    uint16_t divisor = 11932;
    
    uint8_t p61 = inb(0x61);
    outb(0x61, (p61 & ~0x02) | 0x01);
    
    outb(0x43, 0xB0);
    outb(0x42, divisor & 0xFF);
    outb(0x42, (divisor >> 8) & 0xFF);
    
    while ((inb(0x61) & 0x20) == 0) {
        __asm__ volatile ("pause");
    }
    
    outb(0x61, p61);
}

void apic_timer_init(uint32_t hz)
{
    uint32_t ticks_in_10ms;
    uint32_t ticks_per_sec;

    // Use the same physical address mapping as the rest of APIC
    extern uintptr_t acpi_get_local_apic_phys(void);
    uintptr_t phys = acpi_get_local_apic_phys();
    if (!phys) phys = 0xFEE00000;
    apic_regs = (volatile uint32_t *)(PHYS_DIRECT_MAP_BASE + phys);

    // Setup APIC timer divider to 16
    apic_write(APIC_TIMER_DCR, 0x03);
    
    // Setup LVT timer in one-shot mode temporarily (bit 17 = 0)
    // We map it to vector 32 (IRQ 0 equivalent)
    apic_write(APIC_TIMER_LVT, 32);

    // Set Initial Count to max
    apic_write(APIC_TIMER_ICR, 0xFFFFFFFF);

    // Wait 10ms using PIT channel 2
    pit_wait_10ms();

    // Stop the timer
    apic_write(APIC_TIMER_LVT, 32 | 0x10000); // Masked

    // Calculate ticks
    uint32_t final_count = apic_read(APIC_TIMER_CCR);
    ticks_in_10ms = 0xFFFFFFFF - final_count;
    ticks_per_sec = ticks_in_10ms * 100;

    printk("apic: timer calibrated, %u ticks/sec (divider 16)\n", ticks_per_sec);

    // Configure periodic mode (bit 17 = 1) and vector 32
    apic_write(APIC_TIMER_LVT, 32 | 0x20000);

    // Set the initial count for the requested frequency
    uint32_t icr = ticks_per_sec / hz;
    apic_write(APIC_TIMER_DCR, 0x03);
    apic_write(APIC_TIMER_ICR, icr);

    printk("apic: periodic timer started at %u Hz (ICR=%u)\n", hz, icr);
}
