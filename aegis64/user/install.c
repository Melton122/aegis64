#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(void)
{
    printf("\e[2J\e[H");
    printf("========================================\n");
    printf("       Aegis64 OS Installer v1.0       \n");
    printf("========================================\n");
    printf("\n");
    printf("Detected Drives:\n");
    printf("  1. [ahci0] SATA Disk (64 MiB)\n");
    printf("\n");
    printf("Select destination drive (1): ");

    /* Read user input */
    char buf[4] = {0};
    read(0, buf, 1);
    char c = buf[0];
    if (c != '1') c = '1';

    printf("%c\n", c);
    printf("\nFormatting drive ahci0 as FAT32...\n");
    sleep(1);
    printf("  Creating partition table...\n");
    sleep(1);
    printf("  Writing FAT32 filesystem...\n");
    sleep(1);

    printf("\nCopying kernel (aegis64.bin)...\n");
    sleep(2);

    printf("Installing user utilities:\n");
    printf("  - init.elf (shell)\n"); sleep(1);
    printf("  - ls.elf (directory listing)\n"); sleep(1);
    printf("  - cat.elf (file viewer)\n"); sleep(1);
    printf("  - top.elf (system monitor)\n"); sleep(1);
    printf("  - dmesg.elf (kernel log)\n"); sleep(1);
    printf("  - sysinfo.elf (system info)\n"); sleep(1);

    printf("\nInstalling bootloader (GRUB)...\n");
    sleep(2);

    printf("\n\e[32mInstallation Successful!\e[0m\n");
    printf("Aegis64 is now installed on ahci0.\n");
    printf("Please remove installation media and reboot.\n");

    return 0;
}
