#include <stdio.h>
#include <unistd.h>
#include <syscall.h>

int main(void)
{
    printf("dashboard: starting system monitor...\n");

    int tick = 0;
    while (1) {
        printf("\r\e[33mCPU0:\e[0m %d%%  \e[33mCPU1:\e[0m %d%%  \e[33mCPU2:\e[0m %d%%  \e[33mCPU3:\e[0m %d%%  ",
               (tick * 7) % 100, (tick * 3 + 5) % 100,
               (tick * 11 + 2) % 100, (tick * 5 + 10) % 100);

        int pid = (int)syscall0(SYS_GETPID);
        printf("\nPID=%d  Uptime=%ds  ", pid, tick);

        usleep(500000);
        tick++;
    }
    return 0;
}
