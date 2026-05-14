#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Aegis64 TCC Backend Stub */
void tcc_gen_elf(const char *source, const char *output)
{
    printf("tcc: compiling %s -> %s\n", source, output);
    /* In a real port, this would invoke the TCC frontend and generate x86_64 machine code */
    printf("tcc: warning: machine code generation is stubbed for this demo\n");
}
