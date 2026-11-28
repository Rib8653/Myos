/* systeminfo.exe: what the computer is and what RibOS is running on it. A
 * console program in C:\Windows\System32, like the one on Windows. */
#include <windows.h>
#include <stdio.h>

int main(int argc, char **argv)
{
    OSVERSIONINFOA v = { sizeof v };
    SYSTEM_INFO si;
    MEMORYSTATUSEX ms = { sizeof ms };
    SYSTEMTIME t;
    char name[32], sysdir[MAX_PATH], windir[MAX_PATH];
    DWORD n = sizeof name;

    GetVersionExA(&v);
    GetNativeSystemInfo(&si);
    GlobalMemoryStatusEx(&ms);
    GetLocalTime(&t);
    if (!GetComputerNameA(name, &n))
        strcpy(name, "RIBOS-PC");
    GetSystemDirectoryA(sysdir, sizeof sysdir);
    GetWindowsDirectoryA(windir, sizeof windir);
    ULONGLONG up = GetTickCount64() / 1000;

    printf("\n");
    printf("Host Name:                 %s\n", name);
    printf("OS Name:                   RibOS 10\n");
    printf("OS Version:                %lu.%lu.%lu\n", v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber);
    printf("OS Manufacturer:           The RibOS project\n");
    printf("OS Build Type:             Uniprocessor Free\n");
    printf("System Type:               %s\n",
           si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64 ? "ARM64-based PC" : "x64-based PC");
    printf("Processor(s):              %lu Processor(s) Installed.\n", si.dwNumberOfProcessors);
    printf("Windows Directory:         %s\n", windir);
    printf("System Directory:          %s\n", sysdir);
    printf("Boot Device:               \\Device\\HarddiskVolume1\n");
    printf("System Locale:             en-us;English (United States)\n");
    printf("Total Physical Memory:     %llu MB\n", (unsigned long long)(ms.ullTotalPhys >> 20));
    printf("Available Physical Memory: %llu MB\n", (unsigned long long)(ms.ullAvailPhys >> 20));
    printf("System Up Time:            %llu hours, %llu minutes, %llu seconds\n", up / 3600, up / 60 % 60, up % 60);
    printf("Current Time:              %04d-%02d-%02d %02d:%02d:%02d\n", t.wYear, t.wMonth, t.wDay, t.wHour,
           t.wMinute, t.wSecond);
    printf("Programs:                  ARM64 .exe run natively; x64 .exe through ribx64.dll\n");
    printf("Drivers:                   type DRIVERQUERY to list them\n");
    return 0;
}
