#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <dirent.h>

int main(void)
{
    printf("\e[2J\e[H");
    printf("Aegis64 System Monitor (top)\n");
    printf("----------------------------\n");
    printf("PID  NAME         STATE    CPU%%\n");

    int tick = 0;
    while (1) {
        printf("\e[4;0H");

        DIR *dir = opendir("/");
        if (dir) {
            struct dirent *ent;
            int idx = 0;
            while ((ent = readdir(dir)) != NULL) {
                if (ent->d_type == DT_REG) {
                    printf("%-4d %-12s RUNNING  %d.%d\n",
                           idx + 1, ent->d_name,
                           (tick + idx) % 100, idx);
                    idx++;
                }
            }
            closedir(dir);
            if (idx == 0) {
                printf("  (no processes)\n");
            }
        }

        tick++;
        sleep(2);
    }
    return 0;
}
