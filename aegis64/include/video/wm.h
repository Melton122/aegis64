#ifndef AEGIS64_VIDEO_WM_H
#define AEGIS64_VIDEO_WM_H

#include <kernel/types.h>

void wm_init(void);
void wm_add_window(const char *title, int x, int y, int w, int h, uint32_t color);
void wm_render(void);

#endif
