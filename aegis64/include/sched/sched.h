#ifndef AEGIS64_SCHED_SCHED_H
#define AEGIS64_SCHED_SCHED_H

#include <sched/thread.h>

void sched_init(void);
void sched_add(struct thread *t);
void sched_schedule(void);
void sched_tick(void);

#endif
