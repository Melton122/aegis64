#ifndef AEGIS64_KERNEL_MODULE_H
#define AEGIS64_KERNEL_MODULE_H

#include <kernel/types.h>

int module_load(const void *elf_data, uint64_t elf_size);
int module_unload(const char *name);
void module_list_all(void);
void module_init(void);

/* Module entry point macros */
#define module_init(fn) static int (*_module_init)(void) __attribute__((used)) = fn
#define module_exit(fn) static void (*_module_exit)(void) __attribute__((used)) = fn

#endif
