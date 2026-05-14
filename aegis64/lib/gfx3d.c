#include <lib/gfx3d.h>
#include <video/gfx.h>

void gfx3d_draw_triangle(uint32_t *fb, float *zb, int w, int h, struct triangle *tri)
{
    /* Calculate normal */
    struct vec3 v1 = {tri->p[1].x - tri->p[0].x, tri->p[1].y - tri->p[0].y, tri->p[1].z - tri->p[0].z};
    struct vec3 v2 = {tri->p[2].x - tri->p[0].x, tri->p[2].y - tri->p[0].y, tri->p[2].z - tri->p[0].z};
    struct vec3 normal = {
        v1.y * v2.z - v1.z * v2.y,
        v1.z * v2.x - v1.x * v2.z,
        v1.x * v2.y - v1.y * v2.x
    };
    float len2 = normal.x * normal.x + normal.y * normal.y + normal.z * normal.z;
    float len = len2;
    if (len2 > 0.0f) {
        for (int i = 0; i < 8; i++)
            len = 0.5f * (len + len2 / len);
    }
    if (len > 0) { normal.x /= len; normal.y /= len; normal.z /= len; }

    /* Sort vertices by Y */
    struct vec3 p0 = tri->p[0], p1 = tri->p[1], p2 = tri->p[2];
    if (p0.y > p1.y) { struct vec3 t = p0; p0 = p1; p1 = t; }
    if (p0.y > p2.y) { struct vec3 t = p0; p0 = p2; p2 = t; }
    if (p1.y > p2.y) { struct vec3 t = p1; p1 = p2; p2 = t; }

    int x0 = (int)(p0.x * 100 + w/2), y0 = (int)(p0.y * 100 + h/2);
    int x1 = (int)(p1.x * 100 + w/2), y1 = (int)(p1.y * 100 + h/2);
    int x2 = (int)(p2.x * 100 + w/2), y2 = (int)(p2.y * 100 + h/2);

    /* Fill triangle (Scanline) */
    for (int y = y0; y <= y2; y++) {
        if (y < 0 || y >= h) continue;
        float alpha = (float)(y - y0) / (y2 - y0);
        float beta  = (float)(y - y0) / (y1 - y0);
        
        int start_x = x0 + (int)((x2 - x0) * alpha);
        float start_z = p0.z + (p2.z - p0.z) * alpha;
        
        int end_x;
        float end_z;
        
        if (y < y1) {
            end_x = x0 + (int)((x1 - x0) * beta);
            end_z = p0.z + (p1.z - p0.z) * beta;
        } else {
            float gamma = (float)(y - y1) / (y2 - y1);
            end_x = x1 + (int)((x2 - x1) * gamma);
            end_z = p1.z + (p2.z - p1.z) * gamma;
        }
        
        if (start_x > end_x) { 
            int t = start_x; start_x = end_x; end_x = t; 
            float tz = start_z; start_z = end_z; end_z = tz;
        }
        
        for (int x = start_x; x <= end_x; x++) {
            if (x >= 0 && x < w) {
                float z = start_z + (end_z - start_z) * (float)(x - start_x) / (end_x - start_x);
                if (z < zb[y * w + x]) {
                    zb[y * w + x] = z;
                    
                    /* Apply lighting */
                    struct vec3 light_dir = { 0, 0, -1 };
                    float dot = normal.x * light_dir.x + normal.y * light_dir.y + normal.z * light_dir.z;
                    if (dot < 0) dot = 0;
                    
                    uint32_t r = (tri->color >> 16) & 0xFF;
                    uint32_t g = (tri->color >> 8) & 0xFF;
                    uint32_t b = tri->color & 0xFF;
                    
                    r = (uint32_t)(r * dot);
                    g = (uint32_t)(g * dot);
                    b = (uint32_t)(b * dot);
                    
                    fb[y * w + x] = (r << 16) | (g << 8) | b;
                }
            }
        }
    }
}
