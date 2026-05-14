#include <stdio.h>
#include <lib/gfx3d.h>
#include <video/gfx.h>
#include <math.h>
#include <unistd.h>

int main(void)
{
    printf("cube3d: starting 3D rotating cube demo...\n");
    
    struct triangle cube[12];
    (void)cube;
    /* Define cube vertices and triangles here */
    
    float angle = 0;
    while (1) {
        /* Clear screen */
        /* Rotate vertices */
        /* Draw triangles */
        angle += 0.05f;
        sleep(1); /* Simulate frame delay */
    }
    return 0;
}
