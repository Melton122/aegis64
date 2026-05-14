#include <stdio.h>
#include <dirent.h>

int main(int argc, char **argv)
{
    const char *path = ".";
    if (argc > 1) path = argv[1];

    DIR *dir = opendir(path);
    if (!dir) {
        printf("ls: cannot open %s\n", path);
        return 1;
    }

    struct dirent *de;
    while ((de = readdir(dir)) != NULL) {
        if (de->d_type == DT_DIR) {
            printf("\e[34m%s\e[0m  ", de->d_name); /* Blue for dirs */
        } else {
            printf("%s  ", de->d_name);
        }
    }
    printf("\n");
    closedir(dir);
    return 0;
}
