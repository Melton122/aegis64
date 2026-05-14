#include <kernel/tty.h>
#include <kernel/printk.h>
#include <lib/string.h>
#include <mm/slab.h>

static struct tty consoles[NUM_VIRTUAL_CONSOLES];
static int active_console = 0;

void tty_init(void)
{
    for (int i = 0; i < NUM_VIRTUAL_CONSOLES; i++) {
        memset(consoles[i].buffer, 0, sizeof(consoles[i].buffer));
        consoles[i].cursor_x = 0;
        consoles[i].cursor_y = 0;
        consoles[i].color = 0x07; /* Light gray on black */
    }
    printk("tty: initialized %d virtual consoles\n", NUM_VIRTUAL_CONSOLES);
}

void tty_switch(int index)
{
    if (index < 0 || index >= NUM_VIRTUAL_CONSOLES) return;
    active_console = index;
    printk("tty: switched to console %d\n", index + 1);
    /* In a real OS, this would trigger a screen refresh */
}

struct tty *tty_get_active(void)
{
    return &consoles[active_console];
}

void tty_write(int index, const char *buf, size_t len)
{
    if (index < 0 || index >= NUM_VIRTUAL_CONSOLES) return;
    struct tty *t = &consoles[index];
    
    for (size_t i = 0; i < len; i++) {
        if (buf[i] == '\n') {
            t->cursor_x = 0;
            t->cursor_y++;
        } else {
            t->buffer[t->cursor_y * TTY_WIDTH + t->cursor_x] = (t->color << 8) | buf[i];
            t->cursor_x++;
        }
        
        if (t->cursor_x >= TTY_WIDTH) {
            t->cursor_x = 0;
            t->cursor_y++;
        }
        
        if (t->cursor_y >= TTY_HEIGHT) {
            /* Scroll */
            memmove(t->buffer, t->buffer + TTY_WIDTH, (TTY_HEIGHT - 1) * TTY_WIDTH * 2);
            memset(t->buffer + (TTY_HEIGHT - 1) * TTY_WIDTH, 0, TTY_WIDTH * 2);
            t->cursor_y = TTY_HEIGHT - 1;
        }
    }
}
