#include <video/wm.h>
#include <video/gfx.h>
#include <lib/string.h>
#include <mm/slab.h>

#define TERM_COLS 80
#define TERM_ROWS 25

struct term_window {
    char buffer[TERM_ROWS][TERM_COLS];
    uint32_t color[TERM_ROWS][TERM_COLS];
    int cursor_x, cursor_y;
    int ansi_state;
    uint32_t current_fg;
};

#define ANSI_STATE_NORMAL 0
#define ANSI_STATE_ESC    1
#define ANSI_STATE_CSI    2

void term_putc(struct term_window *term, char c)
{
    if (term->ansi_state == ANSI_STATE_ESC) {
        if (c == '[') term->ansi_state = ANSI_STATE_CSI;
        else term->ansi_state = ANSI_STATE_NORMAL;
        return;
    }

    if (term->ansi_state == ANSI_STATE_CSI) {
        /* Simple CSI parser for colors: \e[31m */
        if (c >= '0' && c <= '9') { /* Ignore params for now */ }
        else if (c == 'm') {
            term->current_fg = 0xFF0000; /* Force red for testing */
            term->ansi_state = ANSI_STATE_NORMAL;
        } else {
            term->ansi_state = ANSI_STATE_NORMAL;
        }
        return;
    }

    if (c == '\e') {
        term->ansi_state = ANSI_STATE_ESC;
        return;
    }

    if (c == '\n') {
        term->cursor_x = 0;
        term->cursor_y++;
    } else if (c == '\b') {
        if (term->cursor_x > 0) term->cursor_x--;
    } else {
        term->buffer[term->cursor_y][term->cursor_x] = c;
        term->color[term->cursor_y][term->cursor_x] = term->current_fg;
        term->cursor_x++;
    }

    if (term->cursor_x >= TERM_COLS) {
        term->cursor_x = 0;
        term->cursor_y++;
    }

    if (term->cursor_y >= TERM_ROWS) {
        /* Scroll up */
        memmove(&term->buffer[0], &term->buffer[1], sizeof(term->buffer[0]) * (TERM_ROWS - 1));
        memset(&term->buffer[TERM_ROWS - 1], 0, TERM_COLS);
        term->cursor_y = TERM_ROWS - 1;
    }
}

void term_render(struct term_window *term)
{
    gfx_draw_rect(0, 0, TERM_COLS * 8, TERM_ROWS * 16, 0x000000);
    for (int y = 0; y < TERM_ROWS; y++) {
        for (int x = 0; x < TERM_COLS; x++) {
            if (term->buffer[y][x]) {
                gfx_draw_char(x * 8, y * 16, term->buffer[y][x], term->color[y][x]);
            }
        }
    }
}

void term_init(void)
{
    struct term_window *term = kmalloc(sizeof(struct term_window));
    memset(term, 0, sizeof(*term));
    term->current_fg = 0xFFFFFF;
    wm_add_window("Terminal", 0, 0, 640, 400, 0x000000);
    
    term_putc(term, 'A');
    term_putc(term, 'e');
    term_putc(term, 'g');
    term_putc(term, 'i');
    term_putc(term, 's');
    term_putc(term, '6');
    term_putc(term, '4');
    term_putc(term, ' ');
    term_putc(term, 'T');
    term_putc(term, 'e');
    term_putc(term, 'r');
    term_putc(term, 'm');
    term_putc(term, '\n');
    
    term_render(term);
}
