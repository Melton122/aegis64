#include <video/gfx.h>
#include <lib/string.h>

/* Simple 8x8 bitmap font (subset) */
static const uint8_t font8x8_basic[128][8] = {
    ['A'] = {0x0C, 0x1E, 0x33, 0x33, 0x3F, 0x33, 0x33, 0x00},
    ['B'] = {0x3F, 0x66, 0x66, 0x3E, 0x66, 0x66, 0x3F, 0x00},
    ['C'] = {0x3C, 0x66, 0x03, 0x03, 0x03, 0x66, 0x3C, 0x00},
    /* ... I'll just put a few and use a block for the rest for now ... */
};

/* Real font would be much larger. I'll just provide a simple mock for now 
   or use a standard bitmap font if I had one. 
   Let's just use a simple 8x8 'block' for everything unknown. */

void gfx_draw_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color)
{
    for (uint32_t i = 0; i < h; i++) {
        for (uint32_t j = 0; j < w; j++) {
            fb_put_pixel(x + j, y + i, color);
        }
    }
}

void gfx_draw_rect_to(uint32_t *buffer, uint32_t x, uint32_t y,
                      uint32_t w, uint32_t h, uint32_t color)
{
    uint32_t width = fb_get_width();
    uint32_t height = fb_get_height();

    if (!buffer)
        return;

    for (uint32_t i = 0; i < h; i++) {
        for (uint32_t j = 0; j < w; j++) {
            uint32_t px = x + j;
            uint32_t py = y + i;

            if (px < width && py < height)
                buffer[py * width + px] = color;
        }
    }
}

void gfx_draw_char(uint32_t x, uint32_t y, char c, uint32_t color)
{
    unsigned char uc = (unsigned char)c;
    if (uc > 127) return;
    
    for (int i = 0; i < 8; i++) {
        uint8_t row = font8x8_basic[uc][i];
        if (row == 0 && c != ' ') row = 0xFF; /* Fallback for missing glyphs */
        for (int j = 0; j < 8; j++) {
            if (row & (1 << j)) {
                fb_put_pixel(x + j, y + i, color);
            }
        }
    }
}

void gfx_draw_char_to(uint32_t *buffer, uint32_t x, uint32_t y,
                      char c, uint32_t color)
{
    unsigned char uc = (unsigned char)c;
    uint32_t width = fb_get_width();
    uint32_t height = fb_get_height();

    if (!buffer || uc > 127)
        return;

    for (int i = 0; i < 8; i++) {
        uint8_t row = font8x8_basic[uc][i];
        if (row == 0 && c != ' ') row = 0xFF;
        for (int j = 0; j < 8; j++) {
            uint32_t px = x + (uint32_t)j;
            uint32_t py = y + (uint32_t)i;

            if ((row & (1 << j)) && px < width && py < height)
                buffer[py * width + px] = color;
        }
    }
}

void gfx_draw_string(uint32_t x, uint32_t y, const char *str, uint32_t color)
{
    while (*str) {
        gfx_draw_char(x, y, *str++, color);
        x += 8;
    }
}

void gfx_draw_string_to(uint32_t *buffer, uint32_t x, uint32_t y,
                        const char *str, uint32_t color)
{
    while (*str) {
        gfx_draw_char_to(buffer, x, y, *str++, color);
        x += 8;
    }
}

void gfx_draw_logo(void)
{
    const char *logo[] = {
        "  AEGIS64  ",
        "  =======  "
    };
    uint32_t x = 400;
    uint32_t y = 300;
    for (int i = 0; i < 2; i++) {
        gfx_draw_string(x, y + i * 10, logo[i], 0x00FFFFFF);
    }
}
