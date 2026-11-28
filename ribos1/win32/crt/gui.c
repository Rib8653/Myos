/* RibOS - start-up for Windows GUI programs (WinMain), doing what a
 * C compiler's own start-up code (MinGW's crt2.o, or Microsoft's) does:
 * get the arguments from msvcrt.dll, call main or WinMain, then exit. */
#include <windows.h>

__declspec(dllimport) void exit(int code) __attribute__((noreturn));

void WinMainCRTStartup(void)
{
    /* the command line without the program's name */
    char *cmd = GetCommandLineA();
    if (*cmd == '"') {
        cmd++;
        while (*cmd && *cmd != '"')
            cmd++;
        if (*cmd == '"')
            cmd++;
    } else {
        while (*cmd && *cmd != ' ')
            cmd++;
    }
    while (*cmd == ' ')
        cmd++;
    exit(WinMain(GetModuleHandleA(NULL), NULL, cmd, SW_SHOWDEFAULT));
}

/* the compiler asks for this when a program uses floating point */
int _fltused = 0;
