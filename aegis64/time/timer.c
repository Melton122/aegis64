#include <arch/x86_64/io.h>
#include <kernel/printk.h>
#include <kernel/types.h>
#include <time/timer.h>

#define PIT_CHANNEL0 0x40
#define PIT_COMMAND  0x43
#define PIT_BASE_HZ  1193182u

static volatile uint64_t ticks;
static uint32_t timer_hz;

void timer_init(uint32_t frequency_hz)
{
    uint32_t divisor;

    if (frequency_hz == 0)
        frequency_hz = 100;

    divisor = PIT_BASE_HZ / frequency_hz;
    if (divisor == 0)
        divisor = 1;
    if (divisor > 0xFFFF)
        divisor = 0xFFFF;

    timer_hz = PIT_BASE_HZ / divisor;

    outb(PIT_COMMAND, 0x36);
    outb(PIT_CHANNEL0, (uint8_t)(divisor & 0xFF));
    outb(PIT_CHANNEL0, (uint8_t)((divisor >> 8) & 0xFF));

    printk("timer: pit frequency=%lu hz divisor=%lu\n",
           (unsigned long)timer_hz, (unsigned long)divisor);
}

void timer_tick(void)
{
    ticks++;

    if (ticks == 1 || (timer_hz && (ticks % timer_hz) == 0))
        printk("timer: tick=%lu\n", (unsigned long)ticks);
}

uint64_t timer_ticks(void)
{
    return ticks;
}
