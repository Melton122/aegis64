#ifndef AEGIS64_VIDEO_FB_H
#define AEGIS64_VIDEO_FB_H

#include <kernel/types.h>

void fb_init(uintptr_t mb_addr);
void fb_clear(uint32_t color);
void fb_put_pixel(uint32_t x, uint32_t y, uint32_t color);
void fb_swap_buffers(void);
void fb_present(uint32_t *buffer);

uint32_t fb_get_width(void);
uint32_t fb_get_height(void);

#endif
