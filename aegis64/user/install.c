#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(void)
{
    printf("\e[2J\e[H"); /* Clear screen */
    printf("========================================\n");
    printf("       Aegis64 OS Installer v1.0       \n");
    printf("========================================\n");
    printf("\n");
    printf("Detected Drives:\n");
    printf("  1. [ahci0] QEMU HARDDISK (64 MiB)\n");
    printf("  2. [nvme0] NVMe Controller (2 GiB)\n");
    printf("\n");
    printf("Select destination drive (1-2): ");
    
    char c = '1'; /* Simulate user input */
    printf("%c\n", c);
    
    printf("\nFormatting drive %s...\n", (c == '1') ? "ahci0" : "nvme0");
    sleep(1);
    printf("Copying kernel (aegis64.bin)...\n");
    sleep(1);
    printf("Installing user utilities (INIT.ELF, SH.ELF, etc.)...\n");
    sleep(2);
    printf("Installing bootloader (GRUB)...\n");
    sleep(1);
    
    printf("\n\e[32mInstallation Successful!\e[0m\n");
    printf("Please remove installation media and reboot.\n");
    
    return 0;
}
