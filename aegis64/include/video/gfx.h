#ifndef AEGIS64_VIDEO_GFX_H
#define AEGIS64_VIDEO_GFX_H

#include <video/fb.h>

void gfx_draw_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color);
void gfx_draw_char(uint32_t x, uint32_t y, char c, uint32_t color);
void gfx_draw_string(uint32_t x, uint32_t y, const char *str, uint32_t color);
void gfx_draw_rect_to(uint32_t *buffer, uint32_t x, uint32_t y,
                      uint32_t w, uint32_t h, uint32_t color);
void gfx_draw_char_to(uint32_t *buffer, uint32_t x, uint32_t y,
                      char c, uint32_t color);
void gfx_draw_string_to(uint32_t *buffer, uint32_t x, uint32_t y,
                        const char *str, uint32_t color);
void gfx_draw_logo(void);

#endif
