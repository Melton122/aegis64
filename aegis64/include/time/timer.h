#ifndef AEGIS64_TIME_TIMER_H
#define AEGIS64_TIME_TIMER_H

#include <kernel/types.h>

void timer_init(uint32_t frequency_hz);
void timer_tick(void);
uint64_t timer_ticks(void);

#endif
