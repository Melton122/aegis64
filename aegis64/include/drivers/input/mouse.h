#ifndef AEGIS64_DRIVERS_MOUSE_H
#define AEGIS64_DRIVERS_MOUSE_H

#include <kernel/types.h>

void mouse_init(void);
int mouse_get_x(void);
int mouse_get_y(void);
uint8_t mouse_get_buttons(void);

#endif
