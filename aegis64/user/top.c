#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(void)
{
    printf("\e[2J\e[H"); /* Clear and home */
    printf("Aegis64 System Monitor (top)\n");
    printf("----------------------------\n");
    printf("PID  NAME         STATE    CPU%%\n");

    while (1) {
        printf("\e[4;0H"); /* Move to line 4 */
        /* Simulate process listing */
        printf("1    init         RUNNING  0.1\n");
        printf("2    sh           RUNNING  0.5\n");
        printf("3    top          RUNNING  1.2\n");
        
        sleep(1);
    }
    return 0;
}
