#ifndef USER_LIBC_SYSCALL_H
#define USER_LIBC_SYSCALL_H

#include <stdint.h>
#include <stddef.h>

#define SYS_EXIT      0
#define SYS_WRITE     1
#define SYS_READ      2
#define SYS_YIELD     3
#define SYS_GETPID    4
#define SYS_SLEEP     5
#define SYS_EXEC      6
#define SYS_MMAP      7
#define SYS_WAIT      8
#define SYS_BRK       9
#define SYS_SIGNAL   10
#define SYS_KILL     11
#define SYS_OPEN     12
#define SYS_CLOSE    13
#define SYS_OPENDIR  14
#define SYS_READDIR  15
#define SYS_GETLOG   16
#define SYS_MUNMAP   17
#define SYS_SOCKET   18
#define SYS_BIND     19
#define SYS_LISTEN   20
#define SYS_ACCEPT   21
#define SYS_CONNECT  22
#define SYS_SEND     23
#define SYS_RECV     24
#define SYS_SOCKCLOSE 25
#define SYS_FORK     26
#define SYS_PIPE     27
#define SYS_DUP2     28
#define SYS_GETCWD   29
#define SYS_CHDIR    30
#define SYS_LSEEK    31
#define SYS_UNLINK   32
#define SYS_MKDIR    33
#define SYS_FB_INIT  34
#define SYS_FB_GET_W 35
#define SYS_FB_GET_H 36
#define SYS_FB_CLEAR 37
#define SYS_FB_PUTPX 38
#define SYS_FB_SWAP  39
#define SYS_GFX_RECT 40
#define SYS_GFX_STR  41
#define SYS_MOUSE_POS 42
#define SYS_KBD_NONBLOCK 43
#define SYS_UNAME     44
#define SYS_MEMINFO   45
#define SYS_PS        46
#define SYS_REBOOT    47

int64_t syscall0(uint64_t nr);
int64_t syscall1(uint64_t nr, uint64_t arg0);
int64_t syscall2(uint64_t nr, uint64_t arg0, uint64_t arg1);
int64_t syscall3(uint64_t nr, uint64_t arg0, uint64_t arg1, uint64_t arg2);
int64_t syscall4(uint64_t nr, uint64_t arg0, uint64_t arg1, uint64_t arg2, uint64_t arg3);

#endif
