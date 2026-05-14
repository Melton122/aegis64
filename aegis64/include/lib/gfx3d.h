#ifndef AEGIS64_LIB_GFX3D_H
#define AEGIS64_LIB_GFX3D_H

#include <kernel/types.h>

struct vec3 {
    float x, y, z;
};

struct triangle {
    struct vec3 p[3];
    uint32_t color;
};

void gfx3d_draw_triangle(uint32_t *fb, float *zb, int w, int h,
                         struct triangle *tri);

#endif
