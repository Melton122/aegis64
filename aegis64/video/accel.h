#ifndef AEGIS64_VIDEO_ACCEL_H
#define AEGIS64_VIDEO_ACCEL_H

#include <kernel/types.h>

/* 2D acceleration operations */
void accel_fill_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color);
void accel_copy_rect(uint32_t dst_x, uint32_t dst_y, uint32_t src_x, uint32_t src_y,
                     uint32_t w, uint32_t h, uint32_t *src_buf, uint32_t *dst_buf);
void accel_hline(uint32_t x, uint32_t y, uint32_t len, uint32_t color);
void accel_vline(uint32_t x, uint32_t y, uint32_t len, uint32_t color);
void accel_draw_circle(uint32_t cx, uint32_t cy, uint32_t r, uint32_t color);
void accel_draw_ellipse(uint32_t cx, uint32_t cy, uint32_t rx, uint32_t ry, uint32_t color);

/* Blitting */
void accel_blit(uint32_t *dst, uint32_t dst_w, uint32_t dst_h,
                uint32_t *src, uint32_t src_w, uint32_t src_h,
                int x, int y, int alpha);

/* Alpha blending */
uint32_t accel_blend(uint32_t fg, uint32_t bg, uint8_t alpha);

/* 3D acceleration primitives */
struct vertex3d {
    float x, y, z;
    float u, v;  /* Texture coordinates */
    float nx, ny, nz; /* Normal */
    uint32_t color;
};

struct triangle3d {
    struct vertex3d v[3];
    uint32_t color;
};

void accel_draw_triangle_3d(struct triangle3d *tri, uint32_t *zbuffer, uint32_t *framebuf,
                            uint32_t fb_w, uint32_t fb_h);
void accel_draw_line_3d(int x0, int y0, int x1, int y1, uint32_t color,
                        uint32_t *framebuf, uint32_t fb_w, uint32_t fb_h);
void accel_clear_zbuffer(uint32_t *zbuffer, uint32_t size);

/* Matrix operations */
struct mat4x4 {
    float m[4][4];
};

void accel_mat4_identity(struct mat4x4 *m);
void accel_mat4_multiply(struct mat4x4 *result, struct mat4x4 *a, struct mat4x4 *b);
void accel_mat4_rotate_x(struct mat4x4 *m, float angle);
void accel_mat4_rotate_y(struct mat4x4 *m, float angle);
void accel_mat4_rotate_z(struct mat4x4 *m, float angle);
void accel_mat4_translate(struct mat4x4 *m, float x, float y, float z);
void accel_mat4_perspective(struct mat4x4 *m, float fov, float aspect, float near, float far);
void accel_transform_vertex(struct vertex3d *out, struct vertex3d *in, struct mat4x4 *m);

/* Texture mapping */
void accel_texture_triangle(struct vertex3d *v0, struct vertex3d *v1, struct vertex3d *v2,
                            uint32_t *texture, uint32_t tex_w, uint32_t tex_h,
                            uint32_t *framebuf, uint32_t *zbuffer, uint32_t fb_w, uint32_t fb_h);

#endif
