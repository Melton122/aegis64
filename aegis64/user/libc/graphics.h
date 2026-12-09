#ifndef USER_LIBC_GRAPHICS_H
#define USER_LIBC_GRAPHICS_H

#include <stdint.h>
#include "syscall.h"

static inline uint32_t fb_get_width(void)
{
    return (uint32_t)syscall0(SYS_FB_GET_W);
}

static inline uint32_t fb_get_height(void)
{
    return (uint32_t)syscall0(SYS_FB_GET_H);
}

static inline void fb_clear(uint32_t color)
{
    syscall1(SYS_FB_CLEAR, color);
}

static inline void fb_put_pixel(uint32_t x, uint32_t y, uint32_t color)
{
    syscall3(SYS_FB_PUTPX, x, y, color);
}

static inline void fb_swap_buffers(void)
{
    syscall0(SYS_FB_SWAP);
}

static inline void gfx_draw_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color)
{
    /* Pack w and color into one 64-bit arg since we only have 4 args */
    uint64_t packed = ((uint64_t)color << 32) | w;
    syscall4(SYS_GFX_RECT, x, y, packed, h);
}

static inline void gfx_draw_string(uint32_t x, uint32_t y, const char *s, uint32_t color)
{
    syscall4(SYS_GFX_STR, x, y, (uint64_t)(uintptr_t)s, color);
}

static inline void mouse_get_pos(int *x, int *y)
{
    syscall2(SYS_MOUSE_POS, (uint64_t)(uintptr_t)x, (uint64_t)(uintptr_t)y);
}

static inline int kbd_nonblock(void)
{
    return (int)syscall0(SYS_KBD_NONBLOCK);
}

#endif
