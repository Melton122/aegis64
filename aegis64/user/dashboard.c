#include <stdio.h>
#include <graphics.h>
#include <unistd.h>

int main(void)
{
    /* In a real app, we'd use a windowing library. 
       For now, we'll use raw syscalls to create a window. */
    printf("dashboard: starting system monitor...\n");
    
    /* Simulate a GUI loop */
    while (1) {
        /* Read /proc/stats equivalent */
        printf("\rCPU0: 12%%  CPU1: 8%%  CPU2: 95%%  CPU3: 4%%");
        fflush(stdout);
        sleep(1);
    }
    return 0;
}
