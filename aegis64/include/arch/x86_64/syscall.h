#ifndef AEGIS64_ARCH_X86_64_SYSCALL_H
#define AEGIS64_ARCH_X86_64_SYSCALL_H

#include <kernel/types.h>

/* Syscall numbers */
#define SYS_EXIT    0
#define SYS_WRITE   1
#define SYS_READ    2
#define SYS_YIELD   3
#define SYS_GETPID  4
#define SYS_SLEEP   5
#define SYS_EXEC    6
#define SYS_MMAP    7
#define SYS_WAIT    8
#define SYS_BRK     9
#define SYS_SIGNAL  10
#define SYS_KILL    11
#define SYSCALL_MAX 12

void syscall_init(void);

#endif
