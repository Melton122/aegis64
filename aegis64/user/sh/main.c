#include "../libc/stdio.h"
#include "../libc/string.h"
#include "../libc/stdlib.h"
#include "../libc/syscall.h"
#include "../libc/unistd.h"
#include "../libc/fcntl.h"

#define MAX_LINE 256
#define MAX_ARGS 16

static char cwd[128] = "/";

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
        } else if (c == '\b' || c == 127) {
            if (i > 0) {
                i--;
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

int parse_args(char *line, char **argv)
{
    int argc = 0;
    char *p = line;
    while (*p && argc < MAX_ARGS - 1) {
        while (*p == ' ') p++;
        if (!*p) break;
        argv[argc++] = p;
        while (*p && *p != ' ') p++;
        if (*p) { *p = '\0'; p++; }
    }
    argv[argc] = NULL;
    return argc;
}

/* Find pipe position, split into two commands */
int find_pipe(char *line, char **left, char **right)
{
    for (char *p = line; *p; p++) {
        if (*p == '|') {
            *p = '\0';
            *left = line;
            *right = p + 1;
            while (*(*right) == ' ') (*right)++;
            return 1;
        }
    }
    return 0;
}

static void cmd_help(void)
{
    printf("Built-in commands:\n");
    printf("  help        Show this help\n");
    printf("  echo [args] Print arguments\n");
    printf("  cd [dir]    Change directory\n");
    printf("  pwd         Print working directory\n");
    printf("  clear       Clear screen\n");
    printf("  ls [dir]    List directory contents\n");
    printf("  cat [file]  Print file contents\n");
    printf("  mkdir [dir] Create directory\n");
    printf("  touch [f]   Create empty file\n");
    printf("  rm [file]   Remove file\n");
    printf("  uname [-a]  System information\n");
    printf("  meminfo     Memory information\n");
    printf("  ps          List processes\n");
    printf("  kill [pid]  Kill a process\n");
    printf("  top         System monitor\n");
    printf("  dmesg       Kernel log\n");
    printf("  reboot      Reboot system\n");
    printf("  shutdown    Shutdown system\n");
    printf("  exit        Exit shell\n");
    printf("\nExternal commands from disk: ls, cat, top, dmesg, sysinfo, matrix\n");
}

static void cmd_echo(char **argv)
{
    for (int i = 1; argv[i]; i++) {
        if (i > 1) putchar(' ');
        printf("%s", argv[i]);
    }
    putchar('\n');
}

static void cmd_cd(char **argv)
{
    if (argv[1]) {
        int r = chdir(argv[1]);
        if (r < 0) {
            printf("cd: no such directory: %s\n", argv[1]);
        } else {
            if (argv[1][0] == '/') {
                strncpy(cwd, argv[1], sizeof(cwd) - 1);
                cwd[sizeof(cwd) - 1] = '\0';
            } else {
                /* Simplified path handling */
                int len = strlen(cwd);
                if (cwd[len - 1] != '/') {
                    cwd[len] = '/';
                    cwd[len + 1] = '\0';
                }
                strncat(cwd, argv[1], sizeof(cwd) - strlen(cwd) - 1);
            }
        }
    } else {
        printf("%s\n", cwd);
    }
}

static void cmd_ls(char **argv)
{
    const char *path = argv[1] ? argv[1] : "/";
    int fd = open(path, 0);
    if (fd < 0) {
        printf("ls: cannot access '%s'\n", path);
        return;
    }

    struct dirent entry;
    int idx = 0;
    while (readdir(fd, &entry, idx) == 0) {
        if (entry.name[0] == '\0') break;
        printf("%s\n", entry.name);
        idx++;
    }
    close(fd);
}

static void cmd_cat(char **argv)
{
    if (!argv[1]) {
        printf("cat: missing file operand\n");
        return;
    }
    int fd = open(argv[1], 0);
    if (fd < 0) {
        printf("cat: %s: No such file\n", argv[1]);
        return;
    }
    char buf[1024];
    int n;
    while ((n = read(fd, buf, sizeof(buf) - 1)) > 0) {
        buf[n] = '\0';
        printf("%s", buf);
    }
    close(fd);
}

static void cmd_uname(char **argv)
{
    struct utsname u;
    if (uname(&u) == 0) {
        if (argv[1] && strcmp(argv[1], "-a") == 0) {
            printf("%s %s %s %s %s %s\n",
                   u.sysname, u.nodename, u.release, u.version, u.machine, u.domainname);
        } else {
            printf("%s\n", u.sysname);
        }
    }
}

static void cmd_meminfo(void)
{
    struct meminfo mi;
    if (meminfo(&mi) == 0) {
        printf("Total:  %llu KB\n", (unsigned long long)(mi.total / 1024));
        printf("Free:   %llu KB\n", (unsigned long long)(mi.free / 1024));
        printf("Used:   %llu KB\n", (unsigned long long)(mi.used / 1024));
    }
}

static void cmd_ps(void)
{
    struct ps_entry entries[32];
    int count = ps(entries, 32);
    printf("PID   NAME                STATE\n");
    printf("----  ------------------  -------\n");
    for (int i = 0; i < count; i++) {
        const char *state = "unknown";
        if (entries[i].state == 0) state = "running";
        else if (entries[i].state == 1) state = "zombie";
        printf("%-5d %-18s %s\n", entries[i].pid, entries[i].name, state);
    }
}

static void cmd_kill(char **argv)
{
    if (!argv[1]) {
        printf("kill: missing PID\n");
        return;
    }
    int pid = 0;
    for (char *p = argv[1]; *p; p++) pid = pid * 10 + (*p - '0');
    if (kill(pid, 9) < 0) {
        printf("kill: failed to kill PID %d\n", pid);
    }
}

static void exec_cmd(char **argv)
{
    if (!argv[0]) return;

    if (strcmp(argv[0], "exit") == 0) {
        printf("Goodbye.\n");
        syscall1(SYS_EXIT, 0);
    } else if (strcmp(argv[0], "help") == 0) {
        cmd_help();
    } else if (strcmp(argv[0], "echo") == 0) {
        cmd_echo(argv);
    } else if (strcmp(argv[0], "cd") == 0) {
        cmd_cd(argv);
    } else if (strcmp(argv[0], "pwd") == 0) {
        printf("%s\n", cwd);
    } else if (strcmp(argv[0], "clear") == 0) {
        printf("\033[2J\033[H");
    } else if (strcmp(argv[0], "ls") == 0) {
        cmd_ls(argv);
    } else if (strcmp(argv[0], "cat") == 0) {
        cmd_cat(argv);
    } else if (strcmp(argv[0], "mkdir") == 0) {
        if (argv[1]) {
            if (mkdir(argv[1], 0) < 0)
                printf("mkdir: failed to create '%s'\n", argv[1]);
        } else {
            printf("mkdir: missing operand\n");
        }
    } else if (strcmp(argv[0], "touch") == 0) {
        if (argv[1]) {
            int fd = open(argv[1], 0);
            if (fd >= 0) close(fd);
        } else {
            printf("touch: missing operand\n");
        }
    } else if (strcmp(argv[0], "rm") == 0) {
        if (argv[1]) {
            if (unlink(argv[1]) < 0)
                printf("rm: failed to remove '%s'\n", argv[1]);
        } else {
            printf("rm: missing operand\n");
        }
    } else if (strcmp(argv[0], "uname") == 0) {
        cmd_uname(argv);
    } else if (strcmp(argv[0], "meminfo") == 0) {
        cmd_meminfo();
    } else if (strcmp(argv[0], "ps") == 0) {
        cmd_ps();
    } else if (strcmp(argv[0], "kill") == 0) {
        cmd_kill(argv);
    } else if (strcmp(argv[0], "reboot") == 0) {
        printf("Rebooting...\n");
        reboot(0);
    } else if (strcmp(argv[0], "shutdown") == 0) {
        printf("Shutting down...\n");
        reboot(1);
    } else {
        /* Try external command */
        int64_t pid = syscall1(SYS_EXEC, (uint64_t)argv[0]);
        if (pid < 0) {
            printf("sh: command not found: %s\n", argv[0]);
        } else {
            syscall1(SYS_WAIT, pid);
        }
    }
}

void main(void)
{
    char line[MAX_LINE];
    char *argv[MAX_ARGS];

    /* Ensure cwd is properly initialized and null-terminated.
       The static initializer should handle this, but defensively
       re-initialize in case the ELF loader has .data issues. */
    memset(cwd, 0, sizeof(cwd));
    cwd[0] = '/';

    printf("\nWelcome to Aegis64 Shell v0.1\n");
    printf("Type 'help' for available commands.\n\n");

    while (1) {
        printf("[%s]> ", cwd);
        read_line(line, MAX_LINE);

        if (strlen(line) == 0) continue;

        /* Check for pipe */
        char *left = NULL, *right = NULL;
        if (find_pipe(line, &left, &right)) {
            int pipefd[2];
            if (pipe(pipefd) < 0) {
                printf("sh: pipe failed\n");
                continue;
            }

            int64_t pid1 = fork();
            if (pid1 == 0) {
                dup2(pipefd[1], 1);
                close(pipefd[0]);
                close(pipefd[1]);
                char *largv[MAX_ARGS];
                parse_args(left, largv);
                exec_cmd(largv);
                syscall1(SYS_EXIT, 0);
            }

            int64_t pid2 = fork();
            if (pid2 == 0) {
                dup2(pipefd[0], 0);
                close(pipefd[0]);
                close(pipefd[1]);
                char *rargv[MAX_ARGS];
                parse_args(right, rargv);
                exec_cmd(rargv);
                syscall1(SYS_EXIT, 0);
            }

            close(pipefd[0]);
            close(pipefd[1]);
            syscall1(SYS_WAIT, pid1);
            syscall1(SYS_WAIT, pid2);
        } else {
            parse_args(line, argv);
            if (argv[0]) exec_cmd(argv);
        }
    }
}
