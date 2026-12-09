#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <syscall.h>

#define LOG_BUF_SIZE 4096

int main(void)
{
    printf("Aegis64 Kernel Log (dmesg)\n");
    printf("--------------------------\n");

    char buf[LOG_BUF_SIZE];
    int64_t len = syscall2(SYS_GETLOG, (uint64_t)buf, LOG_BUF_SIZE - 1);

    if (len > 0) {
        buf[len] = '\0';
        printf("%s", buf);
    } else {
        printf("(no kernel log available)\n");
    }

    return 0;
}
