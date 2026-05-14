#include "stdlib.h"
#include "syscall.h"

/* Very simple bump allocator using SYS_MMAP for now.
 * In a real libc, this would manage free lists. */

static void *current_brk = NULL;
static unsigned int rand_state = 1;

void *sbrk(intptr_t increment)
{
    if (current_brk == NULL) {
        /* Initialize brk */
        current_brk = (void *)syscall1(SYS_BRK, 0);
    }
    
    void *old_brk = current_brk;
    if (increment == 0) return old_brk;
    
    uint64_t new_brk = (uint64_t)current_brk + increment;
    int64_t ret = syscall1(SYS_BRK, new_brk);
    
    if (ret == -1) return (void *)-1;
    
    current_brk = (void *)ret;
    return old_brk;
}

void *malloc(size_t size)
{
    if (size == 0) return NULL;

    /* Align size to 16 bytes */
    size = (size + 15) & ~15ULL;

    void *ptr = sbrk(size);
    if (ptr == (void *)-1) return NULL;

    return ptr;
}

void free(void *ptr)
{
    /* Not implemented in this simple bump allocator */
    (void)ptr;
}

void srand(unsigned int seed)
{
    rand_state = seed ? seed : 1;
}

int rand(void)
{
    rand_state = rand_state * 1103515245u + 12345u;
    return (int)((rand_state >> 16) & 0x7FFF);
}
