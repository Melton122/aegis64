#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    /* sys_get_log would be called here via syscall. 
       For now, we'll simulate the output. */
    printf("Aegis64 Kernel Log (dmesg)\n");
    printf("--------------------------\n");
    printf("[0.000000] aegis64: booting...\n");
    printf("[0.001234] mm: initialized pmm\n");
    printf("[0.005678] pci: detected device 00:01:00\n");
    return 0;
}
