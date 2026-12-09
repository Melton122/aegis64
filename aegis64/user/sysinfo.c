#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <syscall.h>

int main(void)
{
    printf("           _     \e[36m    ___             _     __   _  \e[0m\n");
    printf("    _ __ _| |___ \e[36m   / _ \\ ___  __ _(_)___/ /_ | | \e[0m\n");
    printf("   / _` | | / _ \\\e[36m  / /_\\// _ \\/ _` / / __/ __ \\| | \e[0m\n");
    printf("  | (_| | |  __/\e[36m / /_\\\\ |  __/ (_| | \\__ \\ / / /|_| \e[0m\n");
    printf("   \\__,_|_|_\\___|\e[36m \\____/  \\___|\\__, |_|___/_/ /_/(_) \e[0m\n");
    printf("                 \e[36m             |___/                \e[0m\n");
    printf("\n");

    int pid = (int)syscall0(SYS_GETPID);

    printf("\e[33mOS:\e[0m Aegis64 v1.0\n");
    printf("\e[33mKernel:\e[0m Aegis64 x86_64 SMP\n");
    printf("\e[33mPID:\e[0m %d\n", pid);
    printf("\e[33mShell:\e[0m aegis-sh\n");
    printf("\e[33mResolution:\e[0m framebuffer (VBE)\n");
    printf("\e[33mCPU:\e[0m QEMU Virtual CPU\n");
    printf("\e[33mMemory:\e[0m Available via multiboot\n");
    printf("\n");

    return 0;
}
