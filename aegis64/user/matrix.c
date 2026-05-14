#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define COLS 80
#define ROWS 25

int main(void)
{
    printf("\e[2J"); /* Clear screen */
    int drops[COLS];
    for (int i = 0; i < COLS; i++) drops[i] = rand() % ROWS;

    while (1) {
        printf("\e[H"); /* Cursor to top */
        for (int y = 0; y < ROWS; y++) {
            for (int x = 0; x < COLS; x++) {
                if (y == drops[x]) {
                    printf("\e[32m%c\e[0m", (char)(33 + rand() % 94));
                } else if (y < drops[x] && y > drops[x] - 5) {
                    printf("\e[32m.\e[0m");
                } else {
                    printf(" ");
                }
            }
            printf("\n");
        }

        for (int i = 0; i < COLS; i++) {
            drops[i]++;
            if (drops[i] >= ROWS || rand() % 10 == 0) drops[i] = 0;
        }
        
        usleep(50000);
    }
    return 0;
}
