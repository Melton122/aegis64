#ifndef USER_LIBC_STDLIB_H
#define USER_LIBC_STDLIB_H

#include <stddef.h>
#include <stdint.h>

void *malloc(size_t size);
void free(void *ptr);
void *sbrk(intptr_t increment);
int rand(void);
void srand(unsigned int seed);

#endif
