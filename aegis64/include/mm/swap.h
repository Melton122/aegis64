#ifndef AEGIS64_MM_SWAP_H
#define AEGIS64_MM_SWAP_H

#include <kernel/types.h>
#include <kernel/block.h>

void swap_init(struct block_device *dev);
int swap_out(void *phys_addr, uint64_t *swap_id);
int swap_in(uint64_t swap_id, void *phys_addr);
void swap_free(uint64_t swap_id);
int swap_is_used(uint64_t swap_id);

#endif
