#ifndef AEGIS64_KERNEL_TTY_H
#define AEGIS64_KERNEL_TTY_H

#include <kernel/types.h>

#define TTY_WIDTH 80
#define TTY_HEIGHT 25
#define NUM_VIRTUAL_CONSOLES 4

struct tty {
    uint16_t buffer[TTY_WIDTH * TTY_HEIGHT];
    int cursor_x, cursor_y;
    uint8_t color;
};

void tty_init(void);
void tty_switch(int index);
void tty_write(int index, const char *buf, size_t len);
struct tty *tty_get_active(void);

#endif
