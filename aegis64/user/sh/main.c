#include "../libc/stdio.h"
#include "../libc/string.h"
#include "../libc/stdlib.h"
#include "../libc/syscall.h"

#define MAX_LINE 256
#define MAX_ARGS 16

void read_line(char *buf, int max)
{
    int i = 0;
    while (i < max - 1) {
        int c = getchar();
        if (c < 0) {
            syscall0(SYS_YIELD);
            continue;
        }
        
        if (c == '\n' || c == '\r') {
            putchar('\n');
            break;
        } else if (c == '\b') {
            if (i > 0) {
                i--;
                /* Erase character on screen */
                putchar('\b');
                putchar(' ');
                putchar('\b');
            }
        } else {
            putchar(c);
            buf[i++] = (char)c;
        }
    }
    buf[i] = '\0';
}

void parse_args(char *line, char **argv)
{
    int argc = 0;
    char *p = line;
    
    while (*p && argc < MAX_ARGS - 1) {
        while (*p == ' ') p++;
        if (!*p) break;
        
        argv[argc++] = p;
        while (*p && *p != ' ') p++;
        if (*p) {
            *p = '\0';
            p++;
        }
    }
    argv[argc] = NULL;
}

void main(void)
{
    char line[MAX_LINE];
    char *argv[MAX_ARGS];

    printf("\nWelcome to Aegis64 Shell!\n");

    while (1) {
        printf("> ");
        read_line(line, MAX_LINE);
        
        if (strlen(line) == 0) continue;
        
        parse_args(line, argv);
        
        if (!argv[0]) continue;
        
        if (strcmp(argv[0], "exit") == 0) {
            printf("Goodbye.\n");
            syscall1(SYS_EXIT, 0);
        } else if (strcmp(argv[0], "echo") == 0) {
            for (int i = 1; argv[i]; i++) {
                printf("%s ", argv[i]);
            }
            printf("\n");
        } else if (strcmp(argv[0], "help") == 0) {
            printf("Builtin commands: echo, help, exit, malloc_test\n");
            printf("Other commands will be executed from ramfs (e.g. /hello).\n");
        } else if (strcmp(argv[0], "malloc_test") == 0) {
            printf("Allocating 100 bytes...\n");
            char *ptr = malloc(100);
            if (ptr) {
                printf("Allocated at %p. Writing 'Aegis64'...\n", ptr);
                strcpy(ptr, "Aegis64 is awesome!");
                printf("Stored string: %s\n", ptr);
                // free(ptr);
            } else {
                printf("malloc failed!\n");
            }
        } else {
            /* Try to execute */
            int64_t pid = syscall1(SYS_EXEC, (uint64_t)argv[0]);
            if (pid < 0) {
                printf("sh: command not found: %s\n", argv[0]);
            } else {
                syscall1(SYS_WAIT, pid);
            }
        }
    }
}
