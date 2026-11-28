/* WinHello: a Windows console program. It uses the C library (printf,
 * fgets) and kernel32.dll, the same way it would on Windows. Build it for
 * Windows on ARM and it runs there too. */
#include <windows.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    SYSTEMTIME t;
    SYSTEM_INFO si;
    OSVERSIONINFOA v = { sizeof v };
    char name[64], dir[MAX_PATH];

    GetLocalTime(&t);
    GetSystemInfo(&si);
    GetVersionExA(&v);
    GetCurrentDirectoryA(sizeof dir, dir);

    printf("Hello from a Windows program!\n\n");
    printf("  Windows version: %lu.%lu (build %lu)\n", v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber);
    printf("  Processor:       %s, %lu of them\n",
           si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64 ? "ARM64" : si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64 ? "x64" : "other", si.dwNumberOfProcessors);
    printf("  Today:           %04d-%02d-%02d %02d:%02d\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
    printf("  Folder:          %s\n", dir);
    printf("  Arguments:       %d\n\n", argc - 1);
    for (int i = 1; i < argc; i++)
        printf("    argv[%d] = %s\n", i, argv[i]);

    printf("What is your name? ");
    if (fgets(name, sizeof name, stdin)) {
        name[strcspn(name, "\r\n")] = 0;
        printf("Nice to meet you, %s. Let me write that down.\n", name[0] ? name : "stranger");
        FILE *f = fopen("C:\\Documents\\winhello.txt", "w");
        if (f) {
            fprintf(f, "WinHello met %s at %02d:%02d.\n", name, t.wHour, t.wMinute);
            fclose(f);
            printf("Saved to C:\\Documents\\winhello.txt (%.1f%% done).\n", 100.0);
        }
    }
    return 0;
}
