#ifndef USER_LIBC_SYSCALL_H
#define USER_LIBC_SYSCALL_H

#include <stdint.h>
#include <stddef.h>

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

int64_t syscall0(uint64_t nr);
int64_t syscall1(uint64_t nr, uint64_t arg0);
int64_t syscall2(uint64_t nr, uint64_t arg0, uint64_t arg1);
int64_t syscall3(uint64_t nr, uint64_t arg0, uint64_t arg1, uint64_t arg2);
int64_t syscall4(uint64_t nr, uint64_t arg0, uint64_t arg1, uint64_t arg2, uint64_t arg3);

#endif
