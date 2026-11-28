/* Hello: the smallest RibOS program. It writes to the console and reads a
 * line back. Run it from the Command Prompt by typing "hello". */
#include "ribos.h"

int main(int argc, char **argv)
{
    ribos_time_t t;
    local_time(&t);
    printf("Hello from a RibOS program!\n");
    printf("I am %s: I was loaded from the disk and run in user mode.\n", argv[0]);
    if (argc > 1)
        printf("You gave me: %s\n", argv[1]);
    printf("It is %d:%02d.\n\n", t.hour, t.min);
    printf("What is your name? ");
    char name[64];
    if (read_line(name, sizeof name) && name[0])
        printf("Nice to meet you, %s!\n", name);
    else
        printf("Never mind.\n");
    return 0;
}
