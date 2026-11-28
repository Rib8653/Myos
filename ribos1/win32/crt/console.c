/* RibOS - start-up for Windows console programs (main), doing what a
 * C compiler's own start-up code (MinGW's crt2.o, or Microsoft's) does:
 * get the arguments from msvcrt.dll, call main or WinMain, then exit. */
#include <windows.h>

typedef struct { int newmode; } startupinfo_t;
__declspec(dllimport) int __getmainargs(int *argc, char ***argv, char ***env, int glob, startupinfo_t *si);
__declspec(dllimport) void exit(int code) __attribute__((noreturn));

int main(int argc, char **argv);

void mainCRTStartup(void)
{
    int argc;
    char **argv, **env;
    startupinfo_t si = { 0 };
    __getmainargs(&argc, &argv, &env, 0, &si);
    exit(main(argc, argv));
}


/* the compiler asks for this when a program uses floating point */
int _fltused = 0;
