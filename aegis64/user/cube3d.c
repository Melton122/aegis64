#include "libc/stdio.h"
#include "libc/unistd.h"
#include "libc/graphics.h"

/* 3D point */
struct pt3d { int x, y, z; };

/* Rotate point around Y axis */
static struct pt3d rotate_y(struct pt3d p, int angle)
{
    int s = 0, c = 100;
    int a = angle % 360;
    if (a < 0) a += 360;

    /* Simple sin/cos lookup for 0/90/180/270 */
    switch (a / 90) {
        case 0: c = 100 - a; s = a; break;
        case 1: c = -(a - 90); s = 100 - (a - 90); break;
        case 2: c = -(100 - (a - 180)); s = -(a - 180); break;
        case 3: c = (a - 270); s = -(100 - (a - 270)); break;
    }

    struct pt3d r;
    r.x = (p.x * c - p.z * s) / 100;
    r.y = p.y;
    r.z = (p.x * s + p.z * c) / 100;
    return r;
}

/* Project 3D to 2D */
static void project(struct pt3d p, int *sx, int *sy, int w, int h)
{
    int fov = 200;
    int z = p.z + 300;
    if (z < 10) z = 10;
    *sx = w / 2 + (p.x * fov) / z;
    *sy = h / 2 + (p.y * fov) / z;
}

/* Draw a line using Bresenham */
static void draw_line(int x0, int y0, int x1, int y1, unsigned int color)
{
    int dx = (x1 - x0) > 0 ? (x1 - x0) : -(x1 - x0);
    int dy = -(y1 - y0) > 0 ? -(y1 - y0) : (y1 - y0);
    int sx = x0 < x1 ? 1 : -1;
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;

    while (1) {
        gfx_draw_rect(x0, y0, 2, 2, color);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

/* Cube vertices (centered at origin, size 50) */
static struct pt3d cube_verts[8] = {
    {-50, -50, -50}, { 50, -50, -50}, { 50,  50, -50}, {-50,  50, -50},
    {-50, -50,  50}, { 50, -50,  50}, { 50,  50,  50}, {-50,  50,  50},
};

/* 12 edges of the cube */
static int cube_edges[12][2] = {
    {0,1},{1,2},{2,3},{3,0},
    {4,5},{5,6},{6,7},{7,4},
    {0,4},{1,5},{2,6},{3,7},
};

int main(void)
{
    printf("cube3d: 3D rotating cube demo\n");

    int w = fb_get_width();
    int h = fb_get_height();
    int angle = 0;

    while (1) {
        fb_clear(0x00000000);

        /* Draw cube edges */
        for (int i = 0; i < 12; i++) {
            struct pt3d v0 = rotate_y(cube_verts[cube_edges[i][0]], angle);
            struct pt3d v1 = rotate_y(cube_verts[cube_edges[i][1]], angle);

            int sx0, sy0, sx1, sy1;
            project(v0, &sx0, &sy0, w, h);
            project(v1, &sx1, &sy1, w, h);

            draw_line(sx0, sy0, sx1, sy1, 0x0000FF00);
        }

        fb_swap_buffers();
        angle = (angle + 5) % 360;
        usleep(33000);
    }
    return 0;
}
