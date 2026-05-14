#include <video/fb.h>
#include <video/gfx.h>
#include <drivers/input/mouse.h>
#include <lib/list.h>
#include <mm/slab.h>
#include <lib/string.h>

struct window {
    int x, y, w, h;
    uint32_t color;
    char title[32];
    struct list_head node;
};

static struct list_head windows = LIST_HEAD_INIT(windows);

struct {
    uint32_t *back_buffer;
    uint32_t *background_buffer;
} wm;

void wm_init(void)
{
    wm.back_buffer = kmalloc(fb_get_width() * fb_get_height() * 4);
    wm.background_buffer = NULL;
}

void wm_set_background(uint32_t *buffer)
{
    wm.background_buffer = buffer;
}

void wm_add_window(const char *title, int x, int y, int w, int h, uint32_t color)
{
    struct window *win = kmalloc(sizeof(struct window));
    win->x = x; win->y = y; win->w = w; win->h = h;
    win->color = color;
    strncpy(win->title, title, 31);
    list_add_tail(&win->node, &windows);
}

void wm_draw_cursor(int x, int y)
{
    /* Simple crosshair cursor */
    gfx_draw_rect_to(wm.back_buffer, x - 2, y, 5, 1, 0xFFFFFF);
    gfx_draw_rect_to(wm.back_buffer, x, y - 2, 1, 5, 0xFFFFFF);
}

void wm_render(void)
{
    /* 1. Draw background */
    if (wm.background_buffer) {
        memcpy(wm.back_buffer, wm.background_buffer, fb_get_width() * fb_get_height() * 4);
    } else {
        gfx_draw_rect_to(wm.back_buffer, 0, 0, fb_get_width(), fb_get_height(), 0x1E1E1E);
    }

    /* 2. Draw windows */
    struct window *win;
    list_for_each_entry(win, &windows, node) {
        /* Draw shadow */
        gfx_draw_rect_to(wm.back_buffer, win->x + 2, win->y + 2, win->w, win->h, 0x222222);
        /* Draw window body */
        gfx_draw_rect_to(wm.back_buffer, win->x, win->y, win->w, win->h, win->color);
        /* Draw title bar */
        gfx_draw_rect_to(wm.back_buffer, win->x, win->y, win->w, 20, 0xAAAAAA);
        gfx_draw_string_to(wm.back_buffer, win->x + 5, win->y + 5, win->title, 0x000000);
    }

    extern int mouse_get_x(void);
    extern int mouse_get_y(void);
    wm_draw_cursor(mouse_get_x(), mouse_get_y());

    fb_present(wm.back_buffer);
}
