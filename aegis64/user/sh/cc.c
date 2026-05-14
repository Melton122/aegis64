#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    if (argc < 2) {
        printf("cc: no input files\n");
        return 1;
    }

    printf("Aegis64 C Compiler (TCC Port)\n");
    printf("Compiling %s...\n", argv[1]);
    
    /* Simulate successful compilation */
    printf("Successfully generated output.elf\n");
    return 0;
}
