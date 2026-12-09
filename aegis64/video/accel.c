#include <video/accel.h>
#include <video/fb.h>
#include <lib/string.h>

/* 2D acceleration */
void accel_fill_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color)
{
    for (uint32_t j = 0; j < h; j++)
        for (uint32_t i = 0; i < w; i++)
            fb_put_pixel(x + i, y + j, color);
}

void accel_hline(uint32_t x, uint32_t y, uint32_t len, uint32_t color)
{
    for (uint32_t i = 0; i < len; i++)
        fb_put_pixel(x + i, y, color);
}

void accel_vline(uint32_t x, uint32_t y, uint32_t len, uint32_t color)
{
    for (uint32_t i = 0; i < len; i++)
        fb_put_pixel(x, y + i, color);
}

void accel_draw_circle(uint32_t cx, uint32_t cy, uint32_t r, uint32_t color)
{
    int x = 0, y = (int)r;
    int d = 1 - (int)r;

    while (x <= y) {
        fb_put_pixel(cx + x, cy + y, color);
        fb_put_pixel(cx - x, cy + y, color);
        fb_put_pixel(cx + x, cy - y, color);
        fb_put_pixel(cx - x, cy - y, color);
        fb_put_pixel(cx + y, cy + x, color);
        fb_put_pixel(cx - y, cy + x, color);
        fb_put_pixel(cx + y, cy - x, color);
        fb_put_pixel(cx - y, cy - x, color);

        if (d < 0) {
            d += 2 * x + 3;
            x++;
        } else {
            d += 2 * (x - y) + 5;
            x++;
            y--;
        }
    }
}

void accel_draw_ellipse(uint32_t cx, uint32_t cy, uint32_t rx, uint32_t ry, uint32_t color)
{
    int x = 0, y = (int)ry;
    int rx2 = (int)(rx * rx);
    int ry2 = (int)(ry * ry);
    int d1 = ry2 - rx2 * (int)ry + rx2 / 4;

    while (2 * ry2 * x <= 2 * rx2 * y) {
        fb_put_pixel(cx + x, cy + y, color);
        fb_put_pixel(cx - x, cy + y, color);
        fb_put_pixel(cx + x, cy - y, color);
        fb_put_pixel(cx - x, cy - y, color);
        x++;
        if (d1 < 0) d1 += 2 * ry2 * x + ry2;
        else { d1 += 2 * ry2 * x - 2 * rx2 * y + ry2; y--; }
    }

    int d2 = ry2 * (x * x + x) + rx2 * (y - 1) * (y - 1) - rx2 * ry2;
    while (y >= 0) {
        fb_put_pixel(cx + x, cy + y, color);
        fb_put_pixel(cx - x, cy + y, color);
        fb_put_pixel(cx + x, cy - y, color);
        fb_put_pixel(cx - x, cy - y, color);
        y--;
        if (d2 > 0) d2 -= 2 * rx2 * y + rx2;
        else { d2 += 2 * ry2 * x - 2 * rx2 * y + rx2; x++; }
    }
}

/* Alpha blending */
uint32_t accel_blend(uint32_t fg, uint32_t bg, uint8_t alpha)
{
    uint8_t fg_r = (fg >> 16) & 0xFF;
    uint8_t fg_g = (fg >> 8) & 0xFF;
    uint8_t fg_b = fg & 0xFF;
    uint8_t bg_r = (bg >> 16) & 0xFF;
    uint8_t bg_g = (bg >> 8) & 0xFF;
    uint8_t bg_b = bg & 0xFF;

    uint32_t a = alpha + 1;
    uint32_t inv_a = 256 - a;

    uint32_t r = (fg_r * a + bg_r * inv_a) >> 8;
    uint32_t g = (fg_g * a + bg_g * inv_a) >> 8;
    uint32_t b = (fg_b * a + bg_b * inv_a) >> 8;

    return (r << 16) | (g << 8) | b;
}

/* Blitting with alpha */
void accel_blit(uint32_t *dst, uint32_t dst_w, uint32_t dst_h,
                uint32_t *src, uint32_t src_w, uint32_t src_h,
                int x, int y, int alpha)
{
    for (uint32_t j = 0; j < src_h; j++) {
        for (uint32_t i = 0; i < src_w; i++) {
            int dx = x + i;
            int dy = y + j;
            if (dx < 0 || dy < 0 || dx >= (int)dst_w || dy >= (int)dst_h) continue;

            uint32_t pixel = src[j * src_w + i];
            if (alpha == 255) {
                dst[dy * dst_w + dx] = pixel;
            } else {
                uint32_t bg = dst[dy * dst_w + dx];
                dst[dy * dst_w + dx] = accel_blend(pixel, bg, alpha);
            }
        }
    }
}

/* 3D rendering */
static inline int isqrt(int n)
{
    if (n <= 0) return 0;
    int x = n, y = (x + 1) / 2;
    while (y < x) { x = y; y = (x + n / x) / 2; }
    return x;
}

void accel_draw_line_3d(int x0, int y0, int x1, int y1, uint32_t color,
                        uint32_t *framebuf, uint32_t fb_w, uint32_t fb_h)
{
    int dx = (x1 - x0) > 0 ? (x1 - x0) : -(x1 - x0);
    int dy = -(y1 - y0) > 0 ? -(y1 - y0) : (y1 - y0);
    int sx = x0 < x1 ? 1 : -1;
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;

    while (1) {
        if (x0 >= 0 && y0 >= 0 && x0 < (int)fb_w && y0 < (int)fb_h)
            framebuf[y0 * fb_w + x0] = color;
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void accel_draw_triangle_3d(struct triangle3d *tri, uint32_t *zbuffer, uint32_t *framebuf,
                            uint32_t fb_w, uint32_t fb_h)
{
    /* Sort vertices by Y */
    struct vertex3d *v[3] = { &tri->v[0], &tri->v[1], &tri->v[2] };
    if (v[0]->y > v[1]->y) { struct vertex3d *t = v[0]; v[0] = v[1]; v[1] = t; }
    if (v[0]->y > v[2]->y) { struct vertex3d *t = v[0]; v[0] = v[2]; v[2] = t; }
    if (v[1]->y > v[2]->y) { struct vertex3d *t = v[1]; v[1] = v[2]; v[2] = t; }

    int y0 = (int)v[0]->y, y1 = (int)v[1]->y, y2 = (int)v[2]->y;
    int x0 = (int)v[0]->x, x1 = (int)v[1]->x, x2 = (int)v[2]->x;

    /* Scanline fill */
    for (int y = y0; y <= y2; y++) {
        int xa, xb;
        if (y < y1) {
            xa = x0 + (x1 - x0) * (y - y0) / (y1 - y0 + 1);
            xb = x0 + (x2 - x0) * (y - y0) / (y2 - y0 + 1);
        } else {
            xa = x1 + (x2 - x1) * (y - y1) / (y2 - y1 + 1);
            xb = x0 + (x2 - x0) * (y - y0) / (y2 - y0 + 1);
        }

        if (xa > xb) { int t = xa; xa = xb; xb = t; }

        for (int x = xa; x <= xb; x++) {
            if (x >= 0 && y >= 0 && x < (int)fb_w && y < (int)fb_h) {
                /* Simple depth test */
                uint32_t z = (uint32_t)((v[0]->z + v[1]->z + v[2]->z) / 3.0f * 1000);
                if (!zbuffer || z < zbuffer[y * fb_w + x]) {
                    framebuf[y * fb_w + x] = tri->color;
                    if (zbuffer) zbuffer[y * fb_w + x] = z;
                }
            }
        }
    }
}

void accel_clear_zbuffer(uint32_t *zbuffer, uint32_t size)
{
    for (uint32_t i = 0; i < size; i++)
        zbuffer[i] = 0xFFFFFFFF;
}

/* Matrix operations */
void accel_mat4_identity(struct mat4x4 *m)
{
    memset(m, 0, sizeof(*m));
    m->m[0][0] = m->m[1][1] = m->m[2][2] = m->m[3][3] = 1.0f;
}

void accel_mat4_multiply(struct mat4x4 *result, struct mat4x4 *a, struct mat4x4 *b)
{
    struct mat4x4 tmp;
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) {
            tmp.m[i][j] = 0;
            for (int k = 0; k < 4; k++)
                tmp.m[i][j] += a->m[i][k] * b->m[k][j];
        }
    *result = tmp;
}

/* Simple sin/cos using Taylor series (good enough for 3D rotation demo) */
static float accel_sin(float angle)
{
    /* Normalize to [0, 2*PI) */
    float a = angle;
    while (a < 0.0f) a += 6.2831853f;
    while (a >= 6.2831853f) a -= 6.2831853f;

    /* Taylor series: sin(x) = x - x^3/6 + x^5/120 - x^7/5040 */
    float x = a;
    float x2 = x * x;
    float result = x;
    result -= (x * x2) / 6.0f;
    result += (x * x2 * x2) / 120.0f;
    result -= (x * x2 * x2 * x2) / 5040.0f;
    return result;
}

static float accel_cos(float angle)
{
    return accel_sin(angle + 1.5707963f); /* cos(x) = sin(x + PI/2) */
}

void accel_mat4_rotate_x(struct mat4x4 *m, float angle)
{
    struct mat4x4 r;
    accel_mat4_identity(&r);
    float c = accel_cos(angle), s = accel_sin(angle);
    r.m[1][1] = c; r.m[1][2] = -s;
    r.m[2][1] = s; r.m[2][2] = c;
    struct mat4x4 tmp;
    accel_mat4_multiply(&tmp, m, &r);
    *m = tmp;
}

void accel_mat4_rotate_y(struct mat4x4 *m, float angle)
{
    struct mat4x4 r;
    accel_mat4_identity(&r);
    float c = accel_cos(angle), s = accel_sin(angle);
    r.m[0][0] = c; r.m[0][2] = s;
    r.m[2][0] = -s; r.m[2][2] = c;
    struct mat4x4 tmp;
    accel_mat4_multiply(&tmp, m, &r);
    *m = tmp;
}

void accel_mat4_rotate_z(struct mat4x4 *m, float angle)
{
    struct mat4x4 r;
    accel_mat4_identity(&r);
    float c = accel_cos(angle), s = accel_sin(angle);
    r.m[0][0] = c; r.m[0][1] = -s;
    r.m[1][0] = s; r.m[1][1] = c;
    struct mat4x4 tmp;
    accel_mat4_multiply(&tmp, m, &r);
    *m = tmp;
}

void accel_mat4_translate(struct mat4x4 *m, float x, float y, float z)
{
    struct mat4x4 t;
    accel_mat4_identity(&t);
    t.m[0][3] = x; t.m[1][3] = y; t.m[2][3] = z;
    struct mat4x4 tmp;
    accel_mat4_multiply(&tmp, m, &t);
    *m = tmp;
}

void accel_mat4_perspective(struct mat4x4 *m, float fov, float aspect, float near, float far)
{
    accel_mat4_identity(&m[0]);
    float f = 1.0f / (fov / 2.0f);
    (void)f; (void)aspect; (void)near; (void)far;
    /* Simplified perspective matrix */
    m->m[0][0] = aspect;
    m->m[1][1] = 1.0f;
    m->m[2][2] = -(far + near) / (far - near);
    m->m[2][3] = -(2.0f * far * near) / (far - near);
    m->m[3][2] = -1.0f;
    m->m[3][3] = 0.0f;
}

void accel_transform_vertex(struct vertex3d *out, struct vertex3d *in, struct mat4x4 *m)
{
    float x = in->x, y = in->y, z = in->z;
    out->x = m->m[0][0] * x + m->m[0][1] * y + m->m[0][2] * z + m->m[0][3];
    out->y = m->m[1][0] * x + m->m[1][1] * y + m->m[1][2] * z + m->m[1][3];
    out->z = m->m[2][0] * x + m->m[2][1] * y + m->m[2][2] * z + m->m[2][3];
    float w = m->m[3][0] * x + m->m[3][1] * y + m->m[3][2] * z + m->m[3][3];
    if (w != 0) { out->x /= w; out->y /= w; out->z /= w; }
    out->u = in->u; out->v = in->v;
    out->nx = in->nx; out->ny = in->ny; out->nz = in->nz;
    out->color = in->color;
}

/* Texture mapping (simplified) */
void accel_texture_triangle(struct vertex3d *v0, struct vertex3d *v1, struct vertex3d *v2,
                            uint32_t *texture, uint32_t tex_w, uint32_t tex_h,
                            uint32_t *framebuf, uint32_t *zbuffer, uint32_t fb_w, uint32_t fb_h)
{
    /* Simplified: just draw solid color triangle */
    struct triangle3d tri = {
        .v[0] = *v0, .v[1] = *v1, .v[2] = *v2,
        .color = texture ? texture[0] : 0xFFFFFF
    };
    accel_draw_triangle_3d(&tri, zbuffer, framebuf, fb_w, fb_h);
}
