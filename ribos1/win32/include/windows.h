/* RibOS - the part of the Windows API that RibOS has, for building Windows
 * programs with clang (see win32/README.md). The names, types and numbers
 * are the standard Win32 ones, so code written for Windows compiles as it is
 * as long as it sticks to these functions. Programs built with Microsoft's
 * or MinGW's headers and libraries for ARM64 work too: RibOS's DLLs export
 * the same functions under the same names. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef RIB_BUILDING_DLL
#define DECLSPEC_IMPORT __declspec(dllimport)
#else
#define DECLSPEC_IMPORT
#endif
#define WINAPI
#define APIENTRY
#define CALLBACK
#define WINAPIV
#ifndef WINBASEAPI
#define WINBASEAPI DECLSPEC_IMPORT
#endif
#ifndef WINUSERAPI
#define WINUSERAPI DECLSPEC_IMPORT
#endif
#ifndef WINADVAPI
#define WINADVAPI DECLSPEC_IMPORT
#endif
#ifndef WINGDIAPI
#define WINGDIAPI DECLSPEC_IMPORT
#endif
#define CONST const
#define VOID void
#define FAR
#define NEAR
#define IN
#define OUT
#define OPTIONAL
#define UNREFERENCED_PARAMETER(p) ((void)(p))

typedef int BOOL;
typedef unsigned char BYTE, BOOLEAN, UCHAR;
typedef unsigned short WORD, USHORT, ATOM;
typedef unsigned long DWORD, ULONG;          /* 32 bits on Windows (LLP64) */
typedef long LONG;
typedef int INT;
typedef unsigned int UINT;
typedef short SHORT;
typedef char CHAR, CCHAR;
typedef float FLOAT;
typedef long long LONGLONG, LONG64, INT64;
typedef unsigned long long ULONGLONG, DWORD64, ULONG64, UINT64, DWORDLONG;
typedef int64_t INT_PTR, LONG_PTR, SSIZE_T;
typedef uint64_t UINT_PTR, ULONG_PTR, DWORD_PTR, SIZE_T;
typedef wchar_t WCHAR;
typedef WCHAR *LPWSTR, *PWSTR;
typedef const WCHAR *LPCWSTR, *PCWSTR;
typedef CHAR *LPSTR, *PSTR;
typedef const CHAR *LPCSTR, *PCSTR;
typedef void *LPVOID, *PVOID, *HANDLE;
typedef const void *LPCVOID;
typedef BYTE *LPBYTE, *PBYTE;
typedef DWORD *LPDWORD, *PDWORD;
typedef unsigned long long *PDWORD_PTR;
typedef LONG *LPLONG, *PLONG;
typedef BOOL *LPBOOL, *PBOOL;
typedef WORD *LPWORD;
typedef int *LPINT;
typedef UINT_PTR WPARAM;
typedef LONG_PTR LPARAM, LRESULT;
typedef DWORD COLORREF;
typedef HANDLE *PHANDLE, *LPHANDLE;
#ifdef UNICODE
typedef WCHAR TCHAR;
typedef LPWSTR LPTSTR;
typedef LPCWSTR LPCTSTR;
#define TEXT(s) L##s
#else
typedef char TCHAR;
typedef LPSTR LPTSTR;
typedef LPCSTR LPCTSTR;
#define TEXT(s) s
#endif
#define _T(s) TEXT(s)

#define DECLARE_HANDLE(n) typedef struct n##__ { int unused; } *n
DECLARE_HANDLE(HWND);
DECLARE_HANDLE(HINSTANCE);
DECLARE_HANDLE(HDC);
DECLARE_HANDLE(HBRUSH);
DECLARE_HANDLE(HPEN);
DECLARE_HANDLE(HFONT);
DECLARE_HANDLE(HBITMAP);
DECLARE_HANDLE(HICON);
DECLARE_HANDLE(HMENU);
DECLARE_HANDLE(HRGN);
DECLARE_HANDLE(HKEY);
DECLARE_HANDLE(HACCEL);
DECLARE_HANDLE(HPALETTE);
DECLARE_HANDLE(HMONITOR);
DECLARE_HANDLE(HRSRC);
typedef HINSTANCE HMODULE;
typedef HICON HCURSOR;
typedef HANDLE HGDIOBJ, HGLOBAL, HLOCAL;
typedef int (WINAPI *FARPROC)(void);
typedef LRESULT (CALLBACK *WNDPROC)(HWND, UINT, WPARAM, LPARAM);
typedef void (CALLBACK *TIMERPROC)(HWND, UINT, UINT_PTR, DWORD);

#define TRUE 1
#define FALSE 0
#ifndef NULL
#define NULL ((void *)0)
#endif
#define INFINITE 0xFFFFFFFF
#define INVALID_HANDLE_VALUE ((HANDLE)(LONG_PTR)-1)
#define MAX_PATH 260
#define MAKEINTRESOURCEA(i) ((LPSTR)(ULONG_PTR)(WORD)(i))
#define MAKEINTRESOURCEW(i) ((LPWSTR)(ULONG_PTR)(WORD)(i))
#define MAKEINTRESOURCE(i) ((LPTSTR)(ULONG_PTR)(WORD)(i))
#define LOWORD(l) ((WORD)((DWORD_PTR)(l) & 0xFFFF))
#define HIWORD(l) ((WORD)(((DWORD_PTR)(l) >> 16) & 0xFFFF))
#define LOBYTE(w) ((BYTE)((DWORD_PTR)(w) & 0xFF))
#define HIBYTE(w) ((BYTE)(((DWORD_PTR)(w) >> 8) & 0xFF))
#define MAKEWORD(a, b) ((WORD)(((BYTE)(a)) | ((WORD)((BYTE)(b))) << 8))
#define MAKELONG(a, b) ((LONG)(((WORD)(a)) | ((DWORD)((WORD)(b))) << 16))
#define MAKEWPARAM(l, h) ((WPARAM)(DWORD)MAKELONG(l, h))
#define MAKELPARAM(l, h) ((LPARAM)(DWORD)MAKELONG(l, h))
#define GET_X_LPARAM(lp) ((int)(short)LOWORD(lp))
#define GET_Y_LPARAM(lp) ((int)(short)HIWORD(lp))
#define RGB(r, g, b) ((COLORREF)(((BYTE)(r) | ((WORD)((BYTE)(g)) << 8)) | (((DWORD)(BYTE)(b)) << 16)))
#define GetRValue(c) (LOBYTE(c))
#define GetGValue(c) (LOBYTE(((WORD)(c)) >> 8))
#define GetBValue(c) (LOBYTE((c) >> 16))
#define min(a, b) (((a) < (b)) ? (a) : (b))
#define max(a, b) (((a) > (b)) ? (a) : (b))
#define ZeroMemory(p, n) memset((p), 0, (n))
#define CopyMemory(d, s, n) memcpy((d), (s), (n))
#define FillMemory(d, n, c) memset((d), (c), (n))
#ifndef RIB_BUILDING_DLL
#include <string.h>
#else
void *memset(void *, int, size_t);
void *memcpy(void *, const void *, size_t);
#endif

typedef struct { LONG left, top, right, bottom; } RECT, *PRECT, *LPRECT;
typedef const RECT *LPCRECT;
typedef struct { LONG x, y; } POINT, *PPOINT, *LPPOINT;
typedef struct { LONG cx, cy; } SIZE, *PSIZE, *LPSIZE;
typedef struct { DWORD dwLowDateTime, dwHighDateTime; } FILETIME, *PFILETIME, *LPFILETIME;
typedef struct {
    WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds;
} SYSTEMTIME, *PSYSTEMTIME, *LPSYSTEMTIME;
typedef union { struct { DWORD LowPart; LONG HighPart; }; LONGLONG QuadPart; } LARGE_INTEGER, *PLARGE_INTEGER;
typedef union { struct { DWORD LowPart; DWORD HighPart; }; ULONGLONG QuadPart; } ULARGE_INTEGER, *PULARGE_INTEGER;

/* ---- kernel32 ----------------------------------------------------------------- */
#define STD_INPUT_HANDLE  ((DWORD)-10)
#define STD_OUTPUT_HANDLE ((DWORD)-11)
#define STD_ERROR_HANDLE  ((DWORD)-12)
#define GENERIC_READ    0x80000000
#define GENERIC_WRITE   0x40000000
#define FILE_SHARE_READ  1
#define FILE_SHARE_WRITE 2
#define CREATE_NEW        1
#define CREATE_ALWAYS     2
#define OPEN_EXISTING     3
#define OPEN_ALWAYS       4
#define TRUNCATE_EXISTING 5
#define FILE_ATTRIBUTE_READONLY  0x01
#define FILE_ATTRIBUTE_HIDDEN    0x02
#define FILE_ATTRIBUTE_DIRECTORY 0x10
#define FILE_ATTRIBUTE_ARCHIVE   0x20
#define FILE_ATTRIBUTE_NORMAL    0x80
#define INVALID_FILE_ATTRIBUTES ((DWORD)-1)
#define INVALID_FILE_SIZE ((DWORD)0xFFFFFFFF)
#define INVALID_SET_FILE_POINTER ((DWORD)-1)
#define FILE_BEGIN   0
#define FILE_CURRENT 1
#define FILE_END     2
#define FILE_TYPE_UNKNOWN 0
#define FILE_TYPE_DISK    1
#define FILE_TYPE_CHAR    2
#define ERROR_SUCCESS          0
#define ERROR_FILE_NOT_FOUND   2
#define ERROR_TOO_MANY_OPEN_FILES 4
#define ERROR_NOT_OWNER        288
#define ERROR_TOO_MANY_POSTS   298
#define ERROR_TIMEOUT          1460
#define ERROR_PATH_NOT_FOUND   3
#define ERROR_ACCESS_DENIED    5
#define ERROR_INVALID_HANDLE   6
#define ERROR_NOT_ENOUGH_MEMORY 8
#define ERROR_NO_MORE_FILES    18
#define ERROR_HANDLE_EOF       38
#define ERROR_NOT_SUPPORTED    50
#define ERROR_FILE_EXISTS      80
#define ERROR_INVALID_PARAMETER 87
#define ERROR_INSUFFICIENT_BUFFER 122
#define ERROR_OUTOFMEMORY      14
#define ERROR_MORE_DATA        234
#define ERROR_NO_MORE_ITEMS    259
#define ERROR_NO_TOKEN         1008
#define ERROR_MOD_NOT_FOUND    126
#define ERROR_PROC_NOT_FOUND   127
#define ERROR_ALREADY_EXISTS   183
#define ERROR_ENVVAR_NOT_FOUND 203
#define HEAP_ZERO_MEMORY 0x08
#define MEM_COMMIT   0x1000
#define MEM_RESERVE  0x2000
#define MEM_RELEASE  0x8000
#define PAGE_READWRITE 0x04
#define PAGE_EXECUTE_READWRITE 0x40
#define GMEM_FIXED 0
#define GMEM_MOVEABLE 2
#define GMEM_ZEROINIT 0x40
#define GHND (GMEM_MOVEABLE | GMEM_ZEROINIT)
#define GPTR (GMEM_FIXED | GMEM_ZEROINIT)
#define LMEM_FIXED 0
#define LMEM_ZEROINIT 0x40
#define LPTR (LMEM_FIXED | LMEM_ZEROINIT)
#define CP_ACP 0
#define CP_OEMCP 1
#define CP_UTF8 65001
#define WAIT_OBJECT_0 0
#define WAIT_TIMEOUT 258
#define STILL_ACTIVE 259
#define CREATE_SUSPENDED 0x4
#define WAIT_FAILED ((DWORD)0xFFFFFFFF)
#define TLS_OUT_OF_INDEXES ((DWORD)0xFFFFFFFF)
#define DLL_PROCESS_ATTACH 1
#define DLL_PROCESS_DETACH 0
#define DLL_THREAD_ATTACH 2
#define DLL_THREAD_DETACH 3

typedef struct {
    DWORD nLength; LPVOID lpSecurityDescriptor; BOOL bInheritHandle;
} SECURITY_ATTRIBUTES, *LPSECURITY_ATTRIBUTES;
typedef struct {
    DWORD dwFileAttributes; FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime;
    DWORD nFileSizeHigh, nFileSizeLow, dwReserved0, dwReserved1;
    CHAR cFileName[MAX_PATH]; CHAR cAlternateFileName[14];
} WIN32_FIND_DATAA, *LPWIN32_FIND_DATAA;
typedef struct {
    DWORD dwFileAttributes; FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime;
    DWORD nFileSizeHigh, nFileSizeLow, dwReserved0, dwReserved1;
    WCHAR cFileName[MAX_PATH]; WCHAR cAlternateFileName[14];
} WIN32_FIND_DATAW, *LPWIN32_FIND_DATAW;
typedef struct {
    DWORD cb; LPSTR lpReserved, lpDesktop, lpTitle;
    DWORD dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars, dwFillAttribute, dwFlags;
    WORD wShowWindow, cbReserved2; LPBYTE lpReserved2; HANDLE hStdInput, hStdOutput, hStdError;
} STARTUPINFOA, *LPSTARTUPINFOA;
typedef struct {
    DWORD cb; LPWSTR lpReserved, lpDesktop, lpTitle;
    DWORD dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars, dwFillAttribute, dwFlags;
    WORD wShowWindow, cbReserved2; LPBYTE lpReserved2; HANDLE hStdInput, hStdOutput, hStdError;
} STARTUPINFOW, *LPSTARTUPINFOW;
typedef struct { HANDLE hProcess, hThread; DWORD dwProcessId, dwThreadId; } PROCESS_INFORMATION, *LPPROCESS_INFORMATION;
typedef struct {
    union { DWORD dwOemId; struct { WORD wProcessorArchitecture, wReserved; }; };
    DWORD dwPageSize; LPVOID lpMinimumApplicationAddress, lpMaximumApplicationAddress;
    DWORD_PTR dwActiveProcessorMask; DWORD dwNumberOfProcessors, dwProcessorType, dwAllocationGranularity;
    WORD wProcessorLevel, wProcessorRevision;
} SYSTEM_INFO, *LPSYSTEM_INFO;
#define PROCESSOR_ARCHITECTURE_ARM64 12
#define PROCESSOR_ARCHITECTURE_AMD64 9
#define PROCESSOR_ARCHITECTURE_INTEL 0
typedef struct {
    DWORD dwLength, dwMemoryLoad; DWORDLONG ullTotalPhys, ullAvailPhys, ullTotalPageFile, ullAvailPageFile,
    ullTotalVirtual, ullAvailVirtual, ullAvailExtendedVirtual;
} MEMORYSTATUSEX, *LPMEMORYSTATUSEX;
typedef struct {
    DWORD dwOSVersionInfoSize, dwMajorVersion, dwMinorVersion, dwBuildNumber, dwPlatformId; CHAR szCSDVersion[128];
} OSVERSIONINFOA, *LPOSVERSIONINFOA;
typedef struct {
    DWORD dwOSVersionInfoSize, dwMajorVersion, dwMinorVersion, dwBuildNumber, dwPlatformId; WCHAR szCSDVersion[128];
} OSVERSIONINFOW, *LPOSVERSIONINFOW;
typedef struct _RTL_CRITICAL_SECTION {
    PVOID DebugInfo; LONG LockCount, RecursionCount; HANDLE OwningThread, LockSemaphore; ULONG_PTR SpinCount;
} CRITICAL_SECTION, *LPCRITICAL_SECTION;
typedef struct { PVOID Ptr; } SRWLOCK, *PSRWLOCK, CONDITION_VARIABLE, *PCONDITION_VARIABLE;
typedef DWORD (WINAPI *LPTHREAD_START_ROUTINE)(LPVOID);

WINBASEAPI void   WINAPI ExitProcess(UINT code) __attribute__((noreturn));
WINBASEAPI BOOL   WINAPI TerminateProcess(HANDLE h, UINT code);
WINBASEAPI HANDLE WINAPI GetCurrentProcess(void);
WINBASEAPI DWORD  WINAPI GetCurrentProcessId(void);
WINBASEAPI HANDLE WINAPI GetCurrentThread(void);
WINBASEAPI DWORD  WINAPI GetCurrentThreadId(void);
WINBASEAPI LPSTR  WINAPI GetCommandLineA(void);
WINBASEAPI LPWSTR WINAPI GetCommandLineW(void);
WINBASEAPI HMODULE WINAPI GetModuleHandleA(LPCSTR name);
WINBASEAPI HMODULE WINAPI GetModuleHandleW(LPCWSTR name);
WINBASEAPI DWORD  WINAPI GetModuleFileNameA(HMODULE m, LPSTR buf, DWORD n);
WINBASEAPI DWORD  WINAPI GetModuleFileNameW(HMODULE m, LPWSTR buf, DWORD n);
WINBASEAPI FARPROC WINAPI GetProcAddress(HMODULE m, LPCSTR name);
WINBASEAPI HMODULE WINAPI LoadLibraryA(LPCSTR name);
WINBASEAPI HMODULE WINAPI LoadLibraryW(LPCWSTR name);
WINBASEAPI BOOL   WINAPI FreeLibrary(HMODULE m);
WINBASEAPI void   WINAPI GetStartupInfoA(LPSTARTUPINFOA si);
WINBASEAPI void   WINAPI GetStartupInfoW(LPSTARTUPINFOW si);
WINBASEAPI DWORD  WINAPI GetEnvironmentVariableA(LPCSTR name, LPSTR buf, DWORD n);
WINBASEAPI DWORD  WINAPI GetEnvironmentVariableW(LPCWSTR name, LPWSTR buf, DWORD n);
WINBASEAPI LPSTR  WINAPI GetEnvironmentStringsA(void);
WINBASEAPI LPWSTR WINAPI GetEnvironmentStringsW(void);
WINBASEAPI BOOL   WINAPI SetEnvironmentVariableA(LPCSTR name, LPCSTR value);
WINBASEAPI BOOL   WINAPI SetEnvironmentVariableW(LPCWSTR name, LPCWSTR value);
WINBASEAPI BOOL   WINAPI CreateProcessA(LPCSTR app, LPSTR cmd, LPSECURITY_ATTRIBUTES pa, LPSECURITY_ATTRIBUTES ta,
                                        BOOL inherit, DWORD flags, LPVOID env, LPCSTR dir, LPSTARTUPINFOA si,
                                        LPPROCESS_INFORMATION pi);
WINBASEAPI DWORD  WINAPI GetLastError(void);
WINBASEAPI void   WINAPI SetLastError(DWORD e);
WINBASEAPI void   WINAPI OutputDebugStringA(LPCSTR s);
WINBASEAPI void   WINAPI OutputDebugStringW(LPCWSTR s);
WINBASEAPI BOOL   WINAPI IsDebuggerPresent(void);
WINBASEAPI void   WINAPI Sleep(DWORD ms);
WINBASEAPI DWORD  WINAPI GetTickCount(void);
WINBASEAPI ULONGLONG WINAPI GetTickCount64(void);
WINBASEAPI BOOL   WINAPI QueryPerformanceCounter(LARGE_INTEGER *c);
WINBASEAPI BOOL   WINAPI QueryPerformanceFrequency(LARGE_INTEGER *f);
WINBASEAPI void   WINAPI GetLocalTime(LPSYSTEMTIME t);
WINBASEAPI void   WINAPI GetSystemTime(LPSYSTEMTIME t);
WINBASEAPI void   WINAPI GetSystemTimeAsFileTime(LPFILETIME t);
WINBASEAPI BOOL   WINAPI FileTimeToSystemTime(const FILETIME *f, LPSYSTEMTIME t);
WINBASEAPI BOOL   WINAPI SystemTimeToFileTime(const SYSTEMTIME *t, LPFILETIME f);
WINBASEAPI HANDLE WINAPI GetProcessHeap(void);
WINBASEAPI HANDLE WINAPI HeapCreate(DWORD flags, SIZE_T initial, SIZE_T max);
WINBASEAPI BOOL   WINAPI HeapDestroy(HANDLE heap);
WINBASEAPI LPVOID WINAPI HeapAlloc(HANDLE heap, DWORD flags, SIZE_T n);
WINBASEAPI LPVOID WINAPI HeapReAlloc(HANDLE heap, DWORD flags, LPVOID p, SIZE_T n);
WINBASEAPI BOOL   WINAPI HeapFree(HANDLE heap, DWORD flags, LPVOID p);
WINBASEAPI SIZE_T WINAPI HeapSize(HANDLE heap, DWORD flags, LPCVOID p);
WINBASEAPI LPVOID WINAPI VirtualAlloc(LPVOID addr, SIZE_T n, DWORD type, DWORD protect);
WINBASEAPI BOOL   WINAPI VirtualFree(LPVOID addr, SIZE_T n, DWORD type);
WINBASEAPI BOOL   WINAPI VirtualProtect(LPVOID addr, SIZE_T n, DWORD protect, PDWORD old);
WINBASEAPI HGLOBAL WINAPI GlobalAlloc(UINT flags, SIZE_T n);
WINBASEAPI HGLOBAL WINAPI GlobalFree(HGLOBAL h);
WINBASEAPI LPVOID WINAPI GlobalLock(HGLOBAL h);
WINBASEAPI BOOL   WINAPI GlobalUnlock(HGLOBAL h);
WINBASEAPI HLOCAL WINAPI LocalAlloc(UINT flags, SIZE_T n);
WINBASEAPI HLOCAL WINAPI LocalFree(HLOCAL h);
WINBASEAPI void   WINAPI InitializeCriticalSection(LPCRITICAL_SECTION cs);
WINBASEAPI BOOL   WINAPI InitializeCriticalSectionAndSpinCount(LPCRITICAL_SECTION cs, DWORD spin);
WINBASEAPI void   WINAPI EnterCriticalSection(LPCRITICAL_SECTION cs);
WINBASEAPI void   WINAPI LeaveCriticalSection(LPCRITICAL_SECTION cs);
WINBASEAPI void   WINAPI DeleteCriticalSection(LPCRITICAL_SECTION cs);
WINBASEAPI HANDLE WINAPI CreateThread(LPSECURITY_ATTRIBUTES sa, SIZE_T stack, LPTHREAD_START_ROUTINE fn, LPVOID arg,
                                      DWORD flags, LPDWORD id);
WINBASEAPI void   WINAPI ExitThread(DWORD code);
WINBASEAPI DWORD  WINAPI ResumeThread(HANDLE h);
WINBASEAPI BOOL   WINAPI TerminateThread(HANDLE h, DWORD code);
WINBASEAPI BOOL   WINAPI GetExitCodeThread(HANDLE h, LPDWORD code);
WINBASEAPI DWORD  WINAPI GetThreadId(HANDLE h);
WINBASEAPI BOOL   WINAPI SwitchToThread(void);
WINBASEAPI LONG   WINAPI InterlockedIncrement(volatile LONG *p);
WINBASEAPI LONG   WINAPI InterlockedDecrement(volatile LONG *p);
WINBASEAPI LONG   WINAPI InterlockedExchange(volatile LONG *p, LONG v);
WINBASEAPI LONG   WINAPI InterlockedExchangeAdd(volatile LONG *p, LONG v);
WINBASEAPI LONG   WINAPI InterlockedCompareExchange(volatile LONG *p, LONG v, LONG cmp);
WINBASEAPI HANDLE WINAPI CreateEventA(LPSECURITY_ATTRIBUTES sa, BOOL manual, BOOL initial, LPCSTR name);
WINBASEAPI BOOL   WINAPI SetEvent(HANDLE h);
WINBASEAPI BOOL   WINAPI ResetEvent(HANDLE h);
WINBASEAPI DWORD  WINAPI WaitForSingleObject(HANDLE h, DWORD ms);
WINBASEAPI DWORD  WINAPI WaitForMultipleObjects(DWORD n, const HANDLE *h, BOOL all, DWORD ms);
WINBASEAPI HANDLE WINAPI CreateSemaphoreA(LPSECURITY_ATTRIBUTES sa, LONG init, LONG max, LPCSTR name);
WINBASEAPI BOOL   WINAPI ReleaseSemaphore(HANDLE h, LONG n, LPLONG prev);
WINBASEAPI HANDLE WINAPI CreateMutexA(LPSECURITY_ATTRIBUTES sa, BOOL owner, LPCSTR name);
WINBASEAPI BOOL   WINAPI ReleaseMutex(HANDLE h);
WINBASEAPI DWORD  WINAPI TlsAlloc(void);
WINBASEAPI BOOL   WINAPI TlsFree(DWORD i);
WINBASEAPI LPVOID WINAPI TlsGetValue(DWORD i);
WINBASEAPI BOOL   WINAPI TlsSetValue(DWORD i, LPVOID v);
WINBASEAPI HANDLE WINAPI GetStdHandle(DWORD which);
WINBASEAPI BOOL   WINAPI WriteFile(HANDLE h, LPCVOID buf, DWORD n, LPDWORD written, LPVOID overlapped);
WINBASEAPI BOOL   WINAPI ReadFile(HANDLE h, LPVOID buf, DWORD n, LPDWORD got, LPVOID overlapped);
WINBASEAPI BOOL   WINAPI WriteConsoleA(HANDLE h, const void *buf, DWORD n, LPDWORD written, LPVOID reserved);
WINBASEAPI BOOL   WINAPI WriteConsoleW(HANDLE h, const void *buf, DWORD n, LPDWORD written, LPVOID reserved);
WINBASEAPI BOOL   WINAPI ReadConsoleA(HANDLE h, LPVOID buf, DWORD n, LPDWORD got, LPVOID control);
WINBASEAPI BOOL   WINAPI SetConsoleTitleA(LPCSTR title);
WINBASEAPI BOOL   WINAPI SetConsoleTextAttribute(HANDLE h, WORD attr);
WINBASEAPI BOOL   WINAPI AllocConsole(void);
WINBASEAPI BOOL   WINAPI FreeConsole(void);
WINBASEAPI HANDLE WINAPI CreateFileA(LPCSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp,
                                     DWORD flags, HANDLE tmpl);
WINBASEAPI HANDLE WINAPI CreateFileW(LPCWSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp,
                                     DWORD flags, HANDLE tmpl);
WINBASEAPI BOOL   WINAPI CloseHandle(HANDLE h);
WINBASEAPI DWORD  WINAPI GetFileSize(HANDLE h, LPDWORD high);
WINBASEAPI BOOL   WINAPI GetFileSizeEx(HANDLE h, PLARGE_INTEGER size);
WINBASEAPI DWORD  WINAPI SetFilePointer(HANDLE h, LONG dist, PLONG high, DWORD how);
WINBASEAPI BOOL   WINAPI SetEndOfFile(HANDLE h);
WINBASEAPI BOOL   WINAPI FlushFileBuffers(HANDLE h);
WINBASEAPI DWORD  WINAPI GetFileType(HANDLE h);
WINBASEAPI BOOL   WINAPI DeleteFileA(LPCSTR path);
WINBASEAPI BOOL   WINAPI DeleteFileW(LPCWSTR path);
WINBASEAPI BOOL   WINAPI RemoveDirectoryA(LPCSTR path);
WINBASEAPI BOOL   WINAPI RemoveDirectoryW(LPCWSTR path);
WINBASEAPI BOOL   WINAPI CopyFileA(LPCSTR from, LPCSTR to, BOOL fail_if_exists);
WINBASEAPI DWORD  WINAPI GetFullPathNameA(LPCSTR name, DWORD n, LPSTR buf, LPSTR *file);
WINBASEAPI DWORD  WINAPI GetFullPathNameW(LPCWSTR name, DWORD n, LPWSTR buf, LPWSTR *file);
WINBASEAPI BOOL   WINAPI CreateDirectoryA(LPCSTR path, LPSECURITY_ATTRIBUTES sa);
WINBASEAPI BOOL   WINAPI CreateDirectoryW(LPCWSTR path, LPSECURITY_ATTRIBUTES sa);
WINBASEAPI DWORD  WINAPI GetFileAttributesA(LPCSTR path);
WINBASEAPI DWORD  WINAPI GetFileAttributesW(LPCWSTR path);
WINBASEAPI HANDLE WINAPI FindFirstFileA(LPCSTR pattern, LPWIN32_FIND_DATAA fd);
WINBASEAPI HANDLE WINAPI FindFirstFileW(LPCWSTR pattern, LPWIN32_FIND_DATAW fd);
WINBASEAPI BOOL   WINAPI FindNextFileA(HANDLE h, LPWIN32_FIND_DATAA fd);
WINBASEAPI BOOL   WINAPI FindNextFileW(HANDLE h, LPWIN32_FIND_DATAW fd);
WINBASEAPI BOOL   WINAPI FindClose(HANDLE h);
WINBASEAPI DWORD  WINAPI GetCurrentDirectoryA(DWORD n, LPSTR buf);
WINBASEAPI DWORD  WINAPI GetCurrentDirectoryW(DWORD n, LPWSTR buf);
WINBASEAPI BOOL   WINAPI SetCurrentDirectoryA(LPCSTR path);
WINBASEAPI BOOL   WINAPI SetCurrentDirectoryW(LPCWSTR path);
WINBASEAPI int    WINAPI MultiByteToWideChar(UINT cp, DWORD flags, LPCSTR s, int n, LPWSTR out, int outn);
WINBASEAPI int    WINAPI WideCharToMultiByte(UINT cp, DWORD flags, LPCWSTR s, int n, LPSTR out, int outn,
                                             LPCSTR def, LPBOOL used_def);
WINBASEAPI int    WINAPI lstrlenA(LPCSTR s);
WINBASEAPI int    WINAPI lstrlenW(LPCWSTR s);
WINBASEAPI LPSTR  WINAPI lstrcpyA(LPSTR d, LPCSTR s);
WINBASEAPI LPWSTR WINAPI lstrcpyW(LPWSTR d, LPCWSTR s);
WINBASEAPI LPSTR  WINAPI lstrcpynA(LPSTR d, LPCSTR s, int n);
WINBASEAPI LPSTR  WINAPI lstrcatA(LPSTR d, LPCSTR s);
WINBASEAPI LPWSTR WINAPI lstrcatW(LPWSTR d, LPCWSTR s);
WINBASEAPI int    WINAPI lstrcmpA(LPCSTR a, LPCSTR b);
WINBASEAPI int    WINAPI lstrcmpiA(LPCSTR a, LPCSTR b);
WINBASEAPI int    WINAPI lstrcmpW(LPCWSTR a, LPCWSTR b);
WINBASEAPI int    WINAPI lstrcmpiW(LPCWSTR a, LPCWSTR b);
WINBASEAPI DWORD  WINAPI GetVersion(void);
WINBASEAPI BOOL   WINAPI GetVersionExA(LPOSVERSIONINFOA v);
WINBASEAPI BOOL   WINAPI GetVersionExW(LPOSVERSIONINFOW v);
WINBASEAPI void   WINAPI GetSystemInfo(LPSYSTEM_INFO si);
WINBASEAPI void   WINAPI GetNativeSystemInfo(LPSYSTEM_INFO si);
WINBASEAPI BOOL   WINAPI GlobalMemoryStatusEx(LPMEMORYSTATUSEX m);
WINBASEAPI BOOL   WINAPI GetComputerNameA(LPSTR buf, LPDWORD n);
WINBASEAPI UINT   WINAPI GetSystemDirectoryA(LPSTR buf, UINT n);
WINBASEAPI UINT   WINAPI GetWindowsDirectoryA(LPSTR buf, UINT n);
WINBASEAPI BOOL   WINAPI Beep(DWORD freq, DWORD ms);
WINBASEAPI DWORD  WINAPI FormatMessageA(DWORD flags, LPCVOID src, DWORD id, DWORD lang, LPSTR buf, DWORD n, va_list *args);
#define FORMAT_MESSAGE_ALLOCATE_BUFFER 0x100
#define FORMAT_MESSAGE_IGNORE_INSERTS  0x200
#define FORMAT_MESSAGE_FROM_SYSTEM     0x1000

/* ---- user32 -------------------------------------------------------------------- */
#define WM_NULL          0x0000
#define WM_CREATE        0x0001
#define WM_DESTROY       0x0002
#define WM_MOVE          0x0003
#define WM_SIZE          0x0005
#define WM_ACTIVATE      0x0006
#define WM_SETFOCUS      0x0007
#define WM_KILLFOCUS     0x0008
#define WM_ENABLE        0x000A
#define WM_SETTEXT       0x000C
#define WM_GETTEXT       0x000D
#define WM_GETTEXTLENGTH 0x000E
#define WM_PAINT         0x000F
#define WM_CLOSE         0x0010
#define WM_QUIT          0x0012
#define WM_ERASEBKGND    0x0014
#define WM_SHOWWINDOW    0x0018
#define WM_ACTIVATEAPP   0x001C
#define WM_SETCURSOR     0x0020
#define WM_GETMINMAXINFO 0x0024
#define WM_SETFONT       0x0030
#define WM_GETFONT       0x0031
#define WM_WINDOWPOSCHANGED 0x0047
#define WM_NCCREATE      0x0081
#define WM_NCDESTROY     0x0082
#define WM_NCHITTEST     0x0084
#define WM_KEYDOWN       0x0100
#define WM_KEYUP         0x0101
#define WM_CHAR          0x0102
#define WM_SYSKEYDOWN    0x0104
#define WM_SYSKEYUP      0x0105
#define WM_SYSCHAR       0x0106
#define WM_INITDIALOG    0x0110
#define WM_COMMAND       0x0111
#define WM_SYSCOMMAND    0x0112
#define WM_TIMER         0x0113
#define WM_HSCROLL       0x0114
#define WM_VSCROLL       0x0115
#define WM_CTLCOLOREDIT  0x0133
#define WM_CTLCOLORBTN   0x0135
#define WM_CTLCOLORSTATIC 0x0138
#define WM_MOUSEMOVE     0x0200
#define WM_LBUTTONDOWN   0x0201
#define WM_LBUTTONUP     0x0202
#define WM_LBUTTONDBLCLK 0x0203
#define WM_RBUTTONDOWN   0x0204
#define WM_RBUTTONUP     0x0205
#define WM_RBUTTONDBLCLK 0x0206
#define WM_MBUTTONDOWN   0x0207
#define WM_MBUTTONUP     0x0208
#define WM_MOUSEWHEEL    0x020A
#define WM_SIZING        0x0214
#define WM_CAPTURECHANGED 0x0215
#define WM_MOVING        0x0216
#define WM_ENTERSIZEMOVE 0x0231
#define WM_EXITSIZEMOVE  0x0232
#define WM_MOUSELEAVE    0x02A3
#define WM_USER          0x0400
#define WM_APP           0x8000

#define WS_OVERLAPPED   0x00000000L
#define WS_POPUP        0x80000000L
#define WS_CHILD        0x40000000L
#define WS_MINIMIZE     0x20000000L
#define WS_VISIBLE      0x10000000L
#define WS_DISABLED     0x08000000L
#define WS_CLIPSIBLINGS 0x04000000L
#define WS_CLIPCHILDREN 0x02000000L
#define WS_MAXIMIZE     0x01000000L
#define WS_CAPTION      0x00C00000L
#define WS_BORDER       0x00800000L
#define WS_DLGFRAME     0x00400000L
#define WS_VSCROLL      0x00200000L
#define WS_HSCROLL      0x00100000L
#define WS_SYSMENU      0x00080000L
#define WS_THICKFRAME   0x00040000L
#define WS_GROUP        0x00020000L
#define WS_TABSTOP      0x00010000L
#define WS_MINIMIZEBOX  0x00020000L
#define WS_MAXIMIZEBOX  0x00010000L
#define WS_SIZEBOX      WS_THICKFRAME
#define WS_OVERLAPPEDWINDOW (WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX)
#define WS_POPUPWINDOW  (WS_POPUP | WS_BORDER | WS_SYSMENU)
#define WS_EX_DLGMODALFRAME 0x00000001L
#define WS_EX_TOPMOST     0x00000008L
#define WS_EX_TOOLWINDOW  0x00000080L
#define WS_EX_WINDOWEDGE  0x00000100L
#define WS_EX_CLIENTEDGE  0x00000200L
#define WS_EX_APPWINDOW   0x00040000L
#define WS_EX_OVERLAPPEDWINDOW (WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE)
#define CW_USEDEFAULT ((int)0x80000000)

#define CS_VREDRAW  0x0001
#define CS_HREDRAW  0x0002
#define CS_DBLCLKS  0x0008
#define CS_OWNDC    0x0020
#define CS_CLASSDC  0x0040

#define SW_HIDE 0
#define SW_SHOWNORMAL 1
#define SW_NORMAL 1
#define SW_SHOWMINIMIZED 2
#define SW_SHOWMAXIMIZED 3
#define SW_MAXIMIZE 3
#define SW_SHOWNOACTIVATE 4
#define SW_SHOW 5
#define SW_MINIMIZE 6
#define SW_SHOWMINNOACTIVE 7
#define SW_SHOWNA 8
#define SW_RESTORE 9
#define SW_SHOWDEFAULT 10
#define SIZE_RESTORED 0
#define SIZE_MINIMIZED 1
#define SIZE_MAXIMIZED 2

#define SWP_NOSIZE 0x0001
#define SWP_NOMOVE 0x0002
#define SWP_NOZORDER 0x0004
#define SWP_NOREDRAW 0x0008
#define SWP_NOACTIVATE 0x0010
#define SWP_FRAMECHANGED 0x0020
#define SWP_SHOWWINDOW 0x0040
#define SWP_HIDEWINDOW 0x0080
#define HWND_TOP ((HWND)0)
#define HWND_TOPMOST ((HWND)-1)
#define HWND_DESKTOP ((HWND)0)
#define HWND_MESSAGE ((HWND)-3)

#define GWL_WNDPROC   (-4)
#define GWLP_WNDPROC  (-4)
#define GWLP_HINSTANCE (-6)
#define GWLP_HWNDPARENT (-8)
#define GWL_ID        (-12)
#define GWLP_ID       (-12)
#define GWL_STYLE     (-16)
#define GWL_EXSTYLE   (-20)
#define GWL_USERDATA  (-21)
#define GWLP_USERDATA (-21)
#define GCLP_HBRBACKGROUND (-10)

#define MK_LBUTTON 0x0001
#define MK_RBUTTON 0x0002
#define MK_SHIFT   0x0004
#define MK_CONTROL 0x0008
#define MK_MBUTTON 0x0010

#define VK_LBUTTON 0x01
#define VK_RBUTTON 0x02
#define VK_BACK    0x08
#define VK_TAB     0x09
#define VK_RETURN  0x0D
#define VK_SHIFT   0x10
#define VK_CONTROL 0x11
#define VK_MENU    0x12
#define VK_PAUSE   0x13
#define VK_ESCAPE  0x1B
#define VK_SPACE   0x20
#define VK_PRIOR   0x21
#define VK_NEXT    0x22
#define VK_END     0x23
#define VK_HOME    0x24
#define VK_LEFT    0x25
#define VK_UP      0x26
#define VK_RIGHT   0x27
#define VK_DOWN    0x28
#define VK_INSERT  0x2D
#define VK_DELETE  0x2E
#define VK_F1      0x70
#define VK_F2      0x71
#define VK_F3      0x72
#define VK_F4      0x73
#define VK_F5      0x74
#define VK_F10     0x79
#define VK_F12     0x7B
#define VK_OEM_PLUS  0xBB
#define VK_OEM_COMMA 0xBC
#define VK_OEM_MINUS 0xBD
#define VK_OEM_PERIOD 0xBE

#define MB_OK                0x00000000L
#define MB_OKCANCEL          0x00000001L
#define MB_ABORTRETRYIGNORE  0x00000002L
#define MB_YESNOCANCEL       0x00000003L
#define MB_YESNO             0x00000004L
#define MB_RETRYCANCEL       0x00000005L
#define MB_ICONHAND          0x00000010L
#define MB_ICONERROR         MB_ICONHAND
#define MB_ICONSTOP          MB_ICONHAND
#define MB_ICONQUESTION      0x00000020L
#define MB_ICONEXCLAMATION   0x00000030L
#define MB_ICONWARNING       MB_ICONEXCLAMATION
#define MB_ICONASTERISK      0x00000040L
#define MB_ICONINFORMATION   MB_ICONASTERISK
#define MB_DEFBUTTON2        0x00000100L
#define MB_APPLMODAL         0x00000000L
#define MB_SYSTEMMODAL       0x00001000L
#define MB_TASKMODAL         0x00002000L
#define MB_TOPMOST           0x00040000L
#define IDOK     1
#define IDCANCEL 2
#define IDABORT  3
#define IDRETRY  4
#define IDIGNORE 5
#define IDYES    6
#define IDNO     7

#define BS_PUSHBUTTON 0x0
#define BS_DEFPUSHBUTTON 0x1
#define BS_CHECKBOX 0x2
#define BS_AUTOCHECKBOX 0x3
#define BS_RADIOBUTTON 0x4
#define BS_3STATE 0x5
#define BS_AUTO3STATE 0x6
#define BS_GROUPBOX 0x7
#define BS_AUTORADIOBUTTON 0x9
#define BS_OWNERDRAW 0xB
#define BS_TYPEMASK 0xF
#define BN_CLICKED 0
#define BM_GETCHECK 0x00F0
#define BM_SETCHECK 0x00F1
#define BM_CLICK    0x00F5
#define BST_UNCHECKED 0
#define BST_CHECKED 1
#define SS_LEFT 0x0
#define SS_CENTER 0x1
#define SS_RIGHT 0x2
#define SS_SUNKEN 0x1000
#define ES_LEFT 0x0
#define ES_CENTER 0x1
#define ES_RIGHT 0x2
#define ES_MULTILINE 0x4
#define ES_PASSWORD 0x20
#define ES_AUTOVSCROLL 0x40
#define ES_AUTOHSCROLL 0x80
#define ES_READONLY 0x800
#define ES_NUMBER 0x2000
#define EN_CHANGE 0x0300
#define EM_GETSEL 0x00B0
#define EM_SETSEL 0x00B1
#define EM_REPLACESEL 0x00C2
#define EM_SETREADONLY 0x00CF
#define EM_LIMITTEXT 0x00C5

#define COLOR_SCROLLBAR 0
#define COLOR_BACKGROUND 1
#define COLOR_ACTIVECAPTION 2
#define COLOR_WINDOW 5
#define COLOR_WINDOWTEXT 8
#define COLOR_BTNFACE 15
#define COLOR_3DFACE 15
#define COLOR_BTNSHADOW 16
#define COLOR_GRAYTEXT 17
#define COLOR_BTNTEXT 18
#define COLOR_HIGHLIGHT 13
#define COLOR_HIGHLIGHTTEXT 14

#define IDC_ARROW MAKEINTRESOURCE(32512)
#define IDC_IBEAM MAKEINTRESOURCE(32513)
#define IDC_WAIT  MAKEINTRESOURCE(32514)
#define IDC_CROSS MAKEINTRESOURCE(32515)
#define IDC_HAND  MAKEINTRESOURCE(32649)
#define IDI_APPLICATION MAKEINTRESOURCE(32512)
#define IDI_ERROR MAKEINTRESOURCE(32513)
#define IDI_QUESTION MAKEINTRESOURCE(32514)
#define IDI_WARNING MAKEINTRESOURCE(32515)
#define IDI_INFORMATION MAKEINTRESOURCE(32516)

#define SM_CXSCREEN 0
#define SM_CYSCREEN 1
#define SM_CXVSCROLL 2
#define SM_CYHSCROLL 3
#define SM_CYCAPTION 4
#define SM_CXBORDER 5
#define SM_CYBORDER 6
#define SM_CXDLGFRAME 7
#define SM_CYDLGFRAME 8
#define SM_CXICON 11
#define SM_CYICON 12
#define SM_CXCURSOR 13
#define SM_CYCURSOR 14
#define SM_CYMENU 15
#define SM_CXFULLSCREEN 16
#define SM_CYFULLSCREEN 17
#define SM_CXMIN 28
#define SM_CYMIN 29
#define SM_CXFRAME 32
#define SM_CYFRAME 33
#define SM_CXSMICON 49
#define SM_CYSMICON 50
#define SM_CXMAXIMIZED 61
#define SM_CYMAXIMIZED 62
#define SM_CMONITORS 80

#define SPI_GETWORKAREA 0x0030

#define DT_TOP 0x0
#define DT_LEFT 0x0
#define DT_CENTER 0x1
#define DT_RIGHT 0x2
#define DT_VCENTER 0x4
#define DT_BOTTOM 0x8
#define DT_WORDBREAK 0x10
#define DT_SINGLELINE 0x20
#define DT_EXPANDTABS 0x40
#define DT_NOCLIP 0x100
#define DT_CALCRECT 0x400
#define DT_NOPREFIX 0x800
#define DT_END_ELLIPSIS 0x8000

#define PM_NOREMOVE 0x0
#define PM_REMOVE 0x1
#define QS_ALLINPUT 0x04FF

typedef struct { HWND hwnd; UINT message; WPARAM wParam; LPARAM lParam; DWORD time; POINT pt; } MSG, *PMSG, *LPMSG;
typedef struct {
    HDC hdc; BOOL fErase; RECT rcPaint; BOOL fRestore, fIncUpdate; BYTE rgbReserved[32];
} PAINTSTRUCT, *LPPAINTSTRUCT;
typedef struct {
    UINT style; WNDPROC lpfnWndProc; int cbClsExtra, cbWndExtra; HINSTANCE hInstance; HICON hIcon;
    HCURSOR hCursor; HBRUSH hbrBackground; LPCSTR lpszMenuName, lpszClassName;
} WNDCLASSA, *LPWNDCLASSA;
typedef struct {
    UINT style; WNDPROC lpfnWndProc; int cbClsExtra, cbWndExtra; HINSTANCE hInstance; HICON hIcon;
    HCURSOR hCursor; HBRUSH hbrBackground; LPCWSTR lpszMenuName, lpszClassName;
} WNDCLASSW, *LPWNDCLASSW;
typedef struct {
    UINT cbSize, style; WNDPROC lpfnWndProc; int cbClsExtra, cbWndExtra; HINSTANCE hInstance; HICON hIcon;
    HCURSOR hCursor; HBRUSH hbrBackground; LPCSTR lpszMenuName, lpszClassName; HICON hIconSm;
} WNDCLASSEXA, *LPWNDCLASSEXA;
typedef struct {
    UINT cbSize, style; WNDPROC lpfnWndProc; int cbClsExtra, cbWndExtra; HINSTANCE hInstance; HICON hIcon;
    HCURSOR hCursor; HBRUSH hbrBackground; LPCWSTR lpszMenuName, lpszClassName; HICON hIconSm;
} WNDCLASSEXW, *LPWNDCLASSEXW;
typedef struct {
    LPVOID lpCreateParams; HINSTANCE hInstance; HMENU hMenu; HWND hwndParent; int cy, cx, y, x; LONG style;
    LPCSTR lpszName, lpszClass; DWORD dwExStyle;
} CREATESTRUCTA, *LPCREATESTRUCTA;
typedef struct {
    LPVOID lpCreateParams; HINSTANCE hInstance; HMENU hMenu; HWND hwndParent; int cy, cx, y, x; LONG style;
    LPCWSTR lpszName, lpszClass; DWORD dwExStyle;
} CREATESTRUCTW, *LPCREATESTRUCTW;
typedef struct { POINT ptReserved, ptMaxSize, ptMaxPosition, ptMinTrackSize, ptMaxTrackSize; } MINMAXINFO, *LPMINMAXINFO;

WINUSERAPI ATOM    WINAPI RegisterClassA(const WNDCLASSA *wc);
WINUSERAPI ATOM    WINAPI RegisterClassW(const WNDCLASSW *wc);
WINUSERAPI ATOM    WINAPI RegisterClassExA(const WNDCLASSEXA *wc);
WINUSERAPI ATOM    WINAPI RegisterClassExW(const WNDCLASSEXW *wc);
WINUSERAPI BOOL    WINAPI UnregisterClassA(LPCSTR name, HINSTANCE inst);
WINUSERAPI HWND    WINAPI CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR name, DWORD style, int x, int y, int w, int h,
                                          HWND parent, HMENU menu, HINSTANCE inst, LPVOID param);
WINUSERAPI HWND    WINAPI CreateWindowExW(DWORD ex, LPCWSTR cls, LPCWSTR name, DWORD style, int x, int y, int w, int h,
                                          HWND parent, HMENU menu, HINSTANCE inst, LPVOID param);
#define CreateWindowA(c, n, s, x, y, w, h, p, m, i, l) CreateWindowExA(0, c, n, s, x, y, w, h, p, m, i, l)
#define CreateWindowW(c, n, s, x, y, w, h, p, m, i, l) CreateWindowExW(0, c, n, s, x, y, w, h, p, m, i, l)
WINUSERAPI BOOL    WINAPI DestroyWindow(HWND w);
WINUSERAPI LRESULT WINAPI DefWindowProcA(HWND w, UINT msg, WPARAM wp, LPARAM lp);
WINUSERAPI LRESULT WINAPI DefWindowProcW(HWND w, UINT msg, WPARAM wp, LPARAM lp);
WINUSERAPI LRESULT WINAPI CallWindowProcA(WNDPROC p, HWND w, UINT msg, WPARAM wp, LPARAM lp);
WINUSERAPI LRESULT WINAPI CallWindowProcW(WNDPROC p, HWND w, UINT msg, WPARAM wp, LPARAM lp);
WINUSERAPI BOOL    WINAPI ShowWindow(HWND w, int how);
WINUSERAPI BOOL    WINAPI UpdateWindow(HWND w);
WINUSERAPI BOOL    WINAPI GetMessageA(LPMSG m, HWND w, UINT min, UINT max);
WINUSERAPI BOOL    WINAPI GetMessageW(LPMSG m, HWND w, UINT min, UINT max);
WINUSERAPI BOOL    WINAPI PeekMessageA(LPMSG m, HWND w, UINT min, UINT max, UINT remove);
WINUSERAPI BOOL    WINAPI PeekMessageW(LPMSG m, HWND w, UINT min, UINT max, UINT remove);
WINUSERAPI BOOL    WINAPI TranslateMessage(const MSG *m);
WINUSERAPI LRESULT WINAPI DispatchMessageA(const MSG *m);
WINUSERAPI LRESULT WINAPI DispatchMessageW(const MSG *m);
WINUSERAPI BOOL    WINAPI WaitMessage(void);
WINUSERAPI void    WINAPI PostQuitMessage(int code);
WINUSERAPI BOOL    WINAPI PostMessageA(HWND w, UINT msg, WPARAM wp, LPARAM lp);
WINUSERAPI BOOL    WINAPI PostMessageW(HWND w, UINT msg, WPARAM wp, LPARAM lp);
WINUSERAPI LRESULT WINAPI SendMessageA(HWND w, UINT msg, WPARAM wp, LPARAM lp);
WINUSERAPI LRESULT WINAPI SendMessageW(HWND w, UINT msg, WPARAM wp, LPARAM lp);
WINUSERAPI int     WINAPI MessageBoxA(HWND w, LPCSTR text, LPCSTR caption, UINT type);
WINUSERAPI int     WINAPI MessageBoxW(HWND w, LPCWSTR text, LPCWSTR caption, UINT type);
WINUSERAPI BOOL    WINAPI InvalidateRect(HWND w, const RECT *r, BOOL erase);
WINUSERAPI BOOL    WINAPI ValidateRect(HWND w, const RECT *r);
WINUSERAPI HDC     WINAPI BeginPaint(HWND w, LPPAINTSTRUCT ps);
WINUSERAPI BOOL    WINAPI EndPaint(HWND w, const PAINTSTRUCT *ps);
WINUSERAPI HDC     WINAPI GetDC(HWND w);
WINUSERAPI int     WINAPI ReleaseDC(HWND w, HDC dc);
WINUSERAPI BOOL    WINAPI GetClientRect(HWND w, LPRECT r);
WINUSERAPI BOOL    WINAPI GetWindowRect(HWND w, LPRECT r);
WINUSERAPI BOOL    WINAPI AdjustWindowRect(LPRECT r, DWORD style, BOOL menu);
WINUSERAPI BOOL    WINAPI AdjustWindowRectEx(LPRECT r, DWORD style, BOOL menu, DWORD ex);
WINUSERAPI BOOL    WINAPI MoveWindow(HWND w, int x, int y, int cx, int cy, BOOL repaint);
WINUSERAPI BOOL    WINAPI SetWindowPos(HWND w, HWND after, int x, int y, int cx, int cy, UINT flags);
WINUSERAPI BOOL    WINAPI SetWindowTextA(HWND w, LPCSTR s);
WINUSERAPI BOOL    WINAPI SetWindowTextW(HWND w, LPCWSTR s);
WINUSERAPI int     WINAPI GetWindowTextA(HWND w, LPSTR s, int n);
WINUSERAPI int     WINAPI GetWindowTextW(HWND w, LPWSTR s, int n);
WINUSERAPI int     WINAPI GetWindowTextLengthA(HWND w);
WINUSERAPI LONG_PTR WINAPI GetWindowLongPtrA(HWND w, int i);
WINUSERAPI LONG_PTR WINAPI GetWindowLongPtrW(HWND w, int i);
WINUSERAPI LONG_PTR WINAPI SetWindowLongPtrA(HWND w, int i, LONG_PTR v);
WINUSERAPI LONG_PTR WINAPI SetWindowLongPtrW(HWND w, int i, LONG_PTR v);
WINUSERAPI LONG    WINAPI GetWindowLongA(HWND w, int i);
WINUSERAPI LONG    WINAPI SetWindowLongA(HWND w, int i, LONG v);
WINUSERAPI HWND    WINAPI GetDlgItem(HWND w, int id);
WINUSERAPI int     WINAPI GetDlgCtrlID(HWND w);
WINUSERAPI BOOL    WINAPI SetDlgItemTextA(HWND w, int id, LPCSTR s);
WINUSERAPI UINT    WINAPI GetDlgItemTextA(HWND w, int id, LPSTR s, int n);
WINUSERAPI BOOL    WINAPI SetDlgItemInt(HWND w, int id, UINT v, BOOL sign);
WINUSERAPI UINT    WINAPI GetDlgItemInt(HWND w, int id, BOOL *ok, BOOL sign);
WINUSERAPI BOOL    WINAPI CheckDlgButton(HWND w, int id, UINT check);
WINUSERAPI UINT    WINAPI IsDlgButtonChecked(HWND w, int id);
WINUSERAPI HWND    WINAPI GetParent(HWND w);
WINUSERAPI HWND    WINAPI SetFocus(HWND w);
WINUSERAPI HWND    WINAPI GetFocus(void);
WINUSERAPI HWND    WINAPI GetActiveWindow(void);
WINUSERAPI HWND    WINAPI SetActiveWindow(HWND w);
WINUSERAPI BOOL    WINAPI SetForegroundWindow(HWND w);
WINUSERAPI HWND    WINAPI GetForegroundWindow(void);
WINUSERAPI HWND    WINAPI SetCapture(HWND w);
WINUSERAPI BOOL    WINAPI ReleaseCapture(void);
WINUSERAPI HWND    WINAPI GetCapture(void);
WINUSERAPI BOOL    WINAPI EnableWindow(HWND w, BOOL on);
WINUSERAPI BOOL    WINAPI IsWindowEnabled(HWND w);
WINUSERAPI BOOL    WINAPI IsWindow(HWND w);
WINUSERAPI BOOL    WINAPI IsWindowVisible(HWND w);
WINUSERAPI BOOL    WINAPI IsIconic(HWND w);
WINUSERAPI BOOL    WINAPI IsZoomed(HWND w);
WINUSERAPI HWND    WINAPI FindWindowA(LPCSTR cls, LPCSTR name);
WINUSERAPI UINT_PTR WINAPI SetTimer(HWND w, UINT_PTR id, UINT ms, TIMERPROC fn);
WINUSERAPI BOOL    WINAPI KillTimer(HWND w, UINT_PTR id);
WINUSERAPI HCURSOR WINAPI LoadCursorA(HINSTANCE i, LPCSTR name);
WINUSERAPI HCURSOR WINAPI LoadCursorW(HINSTANCE i, LPCWSTR name);
WINUSERAPI HICON   WINAPI LoadIconA(HINSTANCE i, LPCSTR name);
WINUSERAPI HICON   WINAPI LoadIconW(HINSTANCE i, LPCWSTR name);
WINUSERAPI HCURSOR WINAPI SetCursor(HCURSOR c);
WINUSERAPI int     WINAPI ShowCursor(BOOL show);
WINUSERAPI BOOL    WINAPI GetCursorPos(LPPOINT p);
WINUSERAPI BOOL    WINAPI SetCursorPos(int x, int y);
WINUSERAPI BOOL    WINAPI ScreenToClient(HWND w, LPPOINT p);
WINUSERAPI BOOL    WINAPI ClientToScreen(HWND w, LPPOINT p);
WINUSERAPI int     WINAPI GetSystemMetrics(int which);
WINUSERAPI BOOL    WINAPI SystemParametersInfoA(UINT a, UINT b, PVOID p, UINT c);
WINUSERAPI DWORD   WINAPI GetSysColor(int which);
WINUSERAPI HBRUSH  WINAPI GetSysColorBrush(int which);
WINUSERAPI SHORT   WINAPI GetKeyState(int vk);
WINUSERAPI SHORT   WINAPI GetAsyncKeyState(int vk);
WINUSERAPI int     WINAPI FillRect(HDC dc, const RECT *r, HBRUSH b);
WINUSERAPI int     WINAPI FrameRect(HDC dc, const RECT *r, HBRUSH b);
WINUSERAPI int     WINAPI DrawTextA(HDC dc, LPCSTR s, int n, LPRECT r, UINT fmt);
WINUSERAPI int     WINAPI DrawTextW(HDC dc, LPCWSTR s, int n, LPRECT r, UINT fmt);
WINUSERAPI BOOL    WINAPI SetRect(LPRECT r, int l, int t, int ri, int b);
WINUSERAPI BOOL    WINAPI SetRectEmpty(LPRECT r);
WINUSERAPI BOOL    WINAPI CopyRect(LPRECT d, const RECT *s);
WINUSERAPI BOOL    WINAPI InflateRect(LPRECT r, int dx, int dy);
WINUSERAPI BOOL    WINAPI OffsetRect(LPRECT r, int dx, int dy);
WINUSERAPI BOOL    WINAPI PtInRect(const RECT *r, POINT p);
WINUSERAPI BOOL    WINAPI IntersectRect(LPRECT d, const RECT *a, const RECT *b);
WINUSERAPI BOOL    WINAPI UnionRect(LPRECT d, const RECT *a, const RECT *b);
WINUSERAPI BOOL    WINAPI IsRectEmpty(const RECT *r);
WINUSERAPI int     WINAPIV wsprintfA(LPSTR buf, LPCSTR fmt, ...);
WINUSERAPI int     WINAPIV wsprintfW(LPWSTR buf, LPCWSTR fmt, ...);
WINUSERAPI int     WINAPI wvsprintfA(LPSTR buf, LPCSTR fmt, va_list ap);
WINUSERAPI BOOL    WINAPI MessageBeep(UINT type);
WINUSERAPI BOOL    WINAPI OpenClipboard(HWND w);
WINUSERAPI BOOL    WINAPI CloseClipboard(void);
WINUSERAPI BOOL    WINAPI EmptyClipboard(void);
WINUSERAPI HANDLE  WINAPI SetClipboardData(UINT fmt, HANDLE h);
WINUSERAPI HANDLE  WINAPI GetClipboardData(UINT fmt);
WINUSERAPI BOOL    WINAPI IsClipboardFormatAvailable(UINT fmt);
#define CF_TEXT 1
#define CF_UNICODETEXT 13
WINUSERAPI LPSTR   WINAPI CharUpperA(LPSTR s);
WINUSERAPI LPSTR   WINAPI CharLowerA(LPSTR s);
WINUSERAPI LPSTR   WINAPI CharNextA(LPCSTR s);

/* ---- gdi32 --------------------------------------------------------------------- */
#define TRANSPARENT 1
#define OPAQUE 2
#define PS_SOLID 0
#define PS_DASH 1
#define PS_DOT 2
#define PS_NULL 5
#define WHITE_BRUSH 0
#define LTGRAY_BRUSH 1
#define GRAY_BRUSH 2
#define DKGRAY_BRUSH 3
#define BLACK_BRUSH 4
#define NULL_BRUSH 5
#define HOLLOW_BRUSH NULL_BRUSH
#define WHITE_PEN 6
#define BLACK_PEN 7
#define NULL_PEN 8
#define SYSTEM_FONT 13
#define DEFAULT_GUI_FONT 17
#define DC_BRUSH 18
#define DC_PEN 19
#define SRCCOPY 0x00CC0020
#define SRCPAINT 0x00EE0086
#define SRCAND 0x008800C6
#define SRCINVERT 0x00660046
#define BLACKNESS 0x00000042
#define WHITENESS 0x00FF0062
#define PATCOPY 0x00F00021
#define DSTINVERT 0x00550009
#define FW_NORMAL 400
#define FW_BOLD 700
#define DEFAULT_CHARSET 1
#define ANSI_CHARSET 0
#define OUT_DEFAULT_PRECIS 0
#define CLIP_DEFAULT_PRECIS 0
#define DEFAULT_QUALITY 0
#define CLEARTYPE_QUALITY 5
#define DEFAULT_PITCH 0
#define FF_DONTCARE 0
#define FF_SWISS 0x20
#define BI_RGB 0
#define DIB_RGB_COLORS 0
#define TA_LEFT 0
#define TA_RIGHT 2
#define TA_CENTER 6
#define TA_TOP 0
#define TA_BOTTOM 8
#define TA_BASELINE 24
#define HORZRES 8
#define VERTRES 10
#define BITSPIXEL 12
#define LOGPIXELSX 88
#define LOGPIXELSY 90
#define CLR_INVALID 0xFFFFFFFF

typedef struct {
    LONG lfHeight, lfWidth, lfEscapement, lfOrientation, lfWeight;
    BYTE lfItalic, lfUnderline, lfStrikeOut, lfCharSet, lfOutPrecision, lfClipPrecision, lfQuality, lfPitchAndFamily;
    CHAR lfFaceName[32];
} LOGFONTA, *LPLOGFONTA;
typedef struct {
    LONG lfHeight, lfWidth, lfEscapement, lfOrientation, lfWeight;
    BYTE lfItalic, lfUnderline, lfStrikeOut, lfCharSet, lfOutPrecision, lfClipPrecision, lfQuality, lfPitchAndFamily;
    WCHAR lfFaceName[32];
} LOGFONTW, *LPLOGFONTW;
typedef struct {
    LONG tmHeight, tmAscent, tmDescent, tmInternalLeading, tmExternalLeading, tmAveCharWidth, tmMaxCharWidth, tmWeight,
         tmOverhang, tmDigitizedAspectX, tmDigitizedAspectY;
    CHAR tmFirstChar, tmLastChar, tmDefaultChar, tmBreakChar;
    BYTE tmItalic, tmUnderlined, tmStruckOut, tmPitchAndFamily, tmCharSet;
} TEXTMETRICA, *LPTEXTMETRICA;
typedef struct {
    LONG tmHeight, tmAscent, tmDescent, tmInternalLeading, tmExternalLeading, tmAveCharWidth, tmMaxCharWidth, tmWeight,
         tmOverhang, tmDigitizedAspectX, tmDigitizedAspectY;
    WCHAR tmFirstChar, tmLastChar, tmDefaultChar, tmBreakChar;
    BYTE tmItalic, tmUnderlined, tmStruckOut, tmPitchAndFamily, tmCharSet;
} TEXTMETRICW, *LPTEXTMETRICW;
typedef struct { BYTE rgbBlue, rgbGreen, rgbRed, rgbReserved; } RGBQUAD;
typedef struct {
    DWORD biSize; LONG biWidth, biHeight; WORD biPlanes, biBitCount; DWORD biCompression, biSizeImage;
    LONG biXPelsPerMeter, biYPelsPerMeter; DWORD biClrUsed, biClrImportant;
} BITMAPINFOHEADER, *LPBITMAPINFOHEADER;
typedef struct { BITMAPINFOHEADER bmiHeader; RGBQUAD bmiColors[1]; } BITMAPINFO, *LPBITMAPINFO;
typedef struct { LONG bmType, bmWidth, bmHeight, bmWidthBytes; WORD bmPlanes, bmBitsPixel; LPVOID bmBits; } BITMAP;
typedef struct { UINT lopnStyle; POINT lopnWidth; COLORREF lopnColor; } LOGPEN;
typedef struct { UINT lbStyle; COLORREF lbColor; ULONG_PTR lbHatch; } LOGBRUSH;

WINGDIAPI HGDIOBJ  WINAPI GetStockObject(int which);
WINGDIAPI HGDIOBJ  WINAPI SelectObject(HDC dc, HGDIOBJ o);
WINGDIAPI BOOL     WINAPI DeleteObject(HGDIOBJ o);
WINGDIAPI int      WINAPI GetObjectA(HGDIOBJ o, int n, LPVOID out);
WINGDIAPI HBRUSH   WINAPI CreateSolidBrush(COLORREF c);
WINGDIAPI HBRUSH   WINAPI CreateBrushIndirect(const LOGBRUSH *b);
WINGDIAPI HPEN     WINAPI CreatePen(int style, int width, COLORREF c);
WINGDIAPI HFONT    WINAPI CreateFontA(int h, int w, int esc, int orient, int weight, DWORD italic, DWORD underline,
                                      DWORD strike, DWORD charset, DWORD outp, DWORD clip, DWORD quality, DWORD pitch,
                                      LPCSTR face);
WINGDIAPI HFONT    WINAPI CreateFontW(int h, int w, int esc, int orient, int weight, DWORD italic, DWORD underline,
                                      DWORD strike, DWORD charset, DWORD outp, DWORD clip, DWORD quality, DWORD pitch,
                                      LPCWSTR face);
WINGDIAPI HFONT    WINAPI CreateFontIndirectA(const LOGFONTA *lf);
WINGDIAPI HFONT    WINAPI CreateFontIndirectW(const LOGFONTW *lf);
WINGDIAPI COLORREF WINAPI SetTextColor(HDC dc, COLORREF c);
WINGDIAPI COLORREF WINAPI GetTextColor(HDC dc);
WINGDIAPI COLORREF WINAPI SetBkColor(HDC dc, COLORREF c);
WINGDIAPI int      WINAPI SetBkMode(HDC dc, int mode);
WINGDIAPI UINT     WINAPI SetTextAlign(HDC dc, UINT align);
WINGDIAPI COLORREF WINAPI SetDCBrushColor(HDC dc, COLORREF c);
WINGDIAPI COLORREF WINAPI SetDCPenColor(HDC dc, COLORREF c);
WINGDIAPI BOOL     WINAPI TextOutA(HDC dc, int x, int y, LPCSTR s, int n);
WINGDIAPI BOOL     WINAPI TextOutW(HDC dc, int x, int y, LPCWSTR s, int n);
WINGDIAPI BOOL     WINAPI ExtTextOutA(HDC dc, int x, int y, UINT opt, const RECT *r, LPCSTR s, UINT n, const INT *dx);
WINGDIAPI BOOL     WINAPI ExtTextOutW(HDC dc, int x, int y, UINT opt, const RECT *r, LPCWSTR s, UINT n, const INT *dx);
WINGDIAPI BOOL     WINAPI GetTextExtentPoint32A(HDC dc, LPCSTR s, int n, LPSIZE sz);
WINGDIAPI BOOL     WINAPI GetTextExtentPoint32W(HDC dc, LPCWSTR s, int n, LPSIZE sz);
WINGDIAPI BOOL     WINAPI GetTextMetricsA(HDC dc, LPTEXTMETRICA tm);
WINGDIAPI BOOL     WINAPI GetTextMetricsW(HDC dc, LPTEXTMETRICW tm);
WINGDIAPI COLORREF WINAPI SetPixel(HDC dc, int x, int y, COLORREF c);
WINGDIAPI COLORREF WINAPI GetPixel(HDC dc, int x, int y);
WINGDIAPI BOOL     WINAPI MoveToEx(HDC dc, int x, int y, LPPOINT old);
WINGDIAPI BOOL     WINAPI LineTo(HDC dc, int x, int y);
WINGDIAPI BOOL     WINAPI Polyline(HDC dc, const POINT *p, int n);
WINGDIAPI BOOL     WINAPI Polygon(HDC dc, const POINT *p, int n);
WINGDIAPI BOOL     WINAPI Rectangle(HDC dc, int l, int t, int r, int b);
WINGDIAPI BOOL     WINAPI RoundRect(HDC dc, int l, int t, int r, int b, int w, int h);
WINGDIAPI BOOL     WINAPI Ellipse(HDC dc, int l, int t, int r, int b);
WINGDIAPI BOOL     WINAPI PatBlt(HDC dc, int x, int y, int w, int h, DWORD rop);
WINGDIAPI HDC      WINAPI CreateCompatibleDC(HDC dc);
WINGDIAPI BOOL     WINAPI DeleteDC(HDC dc);
WINGDIAPI HBITMAP  WINAPI CreateCompatibleBitmap(HDC dc, int w, int h);
WINGDIAPI HBITMAP  WINAPI CreateBitmap(int w, int h, UINT planes, UINT bpp, const void *bits);
WINGDIAPI HBITMAP  WINAPI CreateDIBSection(HDC dc, const BITMAPINFO *bi, UINT usage, void **bits, HANDLE sec, DWORD off);
WINGDIAPI BOOL     WINAPI BitBlt(HDC d, int x, int y, int w, int h, HDC s, int sx, int sy, DWORD rop);
WINGDIAPI BOOL     WINAPI StretchBlt(HDC d, int x, int y, int w, int h, HDC s, int sx, int sy, int sw, int sh, DWORD rop);
WINGDIAPI int      WINAPI StretchDIBits(HDC dc, int x, int y, int w, int h, int sx, int sy, int sw, int sh,
                                        const void *bits, const BITMAPINFO *bi, UINT usage, DWORD rop);
WINGDIAPI int      WINAPI SetDIBitsToDevice(HDC dc, int x, int y, DWORD w, DWORD h, int sx, int sy, UINT start,
                                            UINT lines, const void *bits, const BITMAPINFO *bi, UINT usage);
WINGDIAPI int      WINAPI GetDeviceCaps(HDC dc, int which);
WINGDIAPI int      WINAPI SaveDC(HDC dc);
WINGDIAPI BOOL     WINAPI RestoreDC(HDC dc, int which);

#ifdef UNICODE
#define RegisterClass RegisterClassW
#define RegisterClassEx RegisterClassExW
#define WNDCLASS WNDCLASSW
#define WNDCLASSEX WNDCLASSEXW
#define CreateWindowEx CreateWindowExW
#define CreateWindow CreateWindowW
#define DefWindowProc DefWindowProcW
#define GetMessage GetMessageW
#define PeekMessage PeekMessageW
#define DispatchMessage DispatchMessageW
#define PostMessage PostMessageW
#define SendMessage SendMessageW
#define MessageBox MessageBoxW
#define SetWindowText SetWindowTextW
#define GetWindowText GetWindowTextW
#define LoadCursor LoadCursorW
#define LoadIcon LoadIconW
#define TextOut TextOutW
#define DrawText DrawTextW
#define GetTextExtentPoint32 GetTextExtentPoint32W
#define CreateFont CreateFontW
#define GetModuleHandle GetModuleHandleW
#define GetCommandLine GetCommandLineW
#define CreateFile CreateFileW
#define wsprintf wsprintfW
#define GetWindowLongPtr GetWindowLongPtrW
#define SetWindowLongPtr SetWindowLongPtrW
#define OutputDebugString OutputDebugStringW
#else
#define RegisterClass RegisterClassA
#define RegisterClassEx RegisterClassExA
#define WNDCLASS WNDCLASSA
#define WNDCLASSEX WNDCLASSEXA
#define CreateWindowEx CreateWindowExA
#define CreateWindow CreateWindowA
#define DefWindowProc DefWindowProcA
#define GetMessage GetMessageA
#define PeekMessage PeekMessageA
#define DispatchMessage DispatchMessageA
#define PostMessage PostMessageA
#define SendMessage SendMessageA
#define MessageBox MessageBoxA
#define SetWindowText SetWindowTextA
#define GetWindowText GetWindowTextA
#define LoadCursor LoadCursorA
#define LoadIcon LoadIconA
#define TextOut TextOutA
#define DrawText DrawTextA
#define GetTextExtentPoint32 GetTextExtentPoint32A
#define CreateFont CreateFontA
#define GetModuleHandle GetModuleHandleA
#define GetCommandLine GetCommandLineA
#define CreateFile CreateFileA
#define wsprintf wsprintfA
#define GetWindowLongPtr GetWindowLongPtrA
#define SetWindowLongPtr SetWindowLongPtrA
#define OutputDebugString OutputDebugStringA
#endif

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show);

/* ---- list boxes and combo boxes (user32.dll) ------------------------------------------- */
#define LB_ADDSTRING 0x0180
#define LB_INSERTSTRING 0x0181
#define LB_DELETESTRING 0x0182
#define LB_RESETCONTENT 0x0184
#define LB_SETCURSEL 0x0186
#define LB_GETCURSEL 0x0188
#define LB_GETTEXT 0x0189
#define LB_GETTEXTLEN 0x018A
#define LB_GETCOUNT 0x018B
#define LB_FINDSTRING 0x018F
#define LB_GETITEMDATA 0x0199
#define LB_SETITEMDATA 0x019A
#define LB_FINDSTRINGEXACT 0x01A2
#define LB_ERR (-1)
#define LBS_NOTIFY 0x0001L
#define LBS_SORT   0x0002L
#define LBN_SELCHANGE 1
#define LBN_DBLCLK    2
#define CB_ADDSTRING 0x0143
#define CB_DELETESTRING 0x0144
#define CB_GETCOUNT 0x0146
#define CB_GETCURSEL 0x0147
#define CB_GETLBTEXT 0x0148
#define CB_GETLBTEXTLEN 0x0149
#define CB_INSERTSTRING 0x014A
#define CB_RESETCONTENT 0x014B
#define CB_FINDSTRING 0x014C
#define CB_SETCURSEL 0x014E
#define CB_SHOWDROPDOWN 0x014F
#define CB_GETITEMDATA 0x0150
#define CB_SETITEMDATA 0x0151
#define CB_FINDSTRINGEXACT 0x0158
#define CB_ERR (-1)
#define CBS_SIMPLE       0x0001L
#define CBS_DROPDOWN     0x0002L
#define CBS_DROPDOWNLIST 0x0003L
#define CBS_SORT         0x0100L
#define CBN_SELCHANGE 1
#define CBN_DROPDOWN  7
#define CBN_CLOSEUP   8
WINUSERAPI LRESULT WINAPI SendDlgItemMessageA(HWND h, int id, UINT msg, WPARAM wp, LPARAM lp);
WINUSERAPI LRESULT WINAPI SendDlgItemMessageW(HWND h, int id, UINT msg, WPARAM wp, LPARAM lp);

/* ---- menus, accelerators and dialog boxes (user32.dll) --------------------------------- */
#define MF_STRING       0x0000
#define MF_BYCOMMAND    0x0000
#define MF_ENABLED      0x0000
#define MF_UNCHECKED    0x0000
#define MF_GRAYED       0x0001
#define MF_DISABLED     0x0002
#define MF_BITMAP       0x0004
#define MF_CHECKED      0x0008
#define MF_POPUP        0x0010
#define MF_MENUBARBREAK 0x0020
#define MF_MENUBREAK    0x0040
#define MF_END          0x0080
#define MF_OWNERDRAW    0x0100
#define MF_BYPOSITION   0x0400
#define MF_SEPARATOR    0x0800
#define MF_DEFAULT      0x1000
#define MFT_STRING      MF_STRING
#define MFT_SEPARATOR   MF_SEPARATOR
#define MFT_RADIOCHECK  0x0200
#define MFS_GRAYED      0x0003
#define MFS_DISABLED    MFS_GRAYED
#define MFS_CHECKED     MF_CHECKED
#define MFS_ENABLED     0
#define MFS_DEFAULT     MF_DEFAULT
#define MIIM_STATE      0x0001
#define MIIM_ID         0x0002
#define MIIM_SUBMENU    0x0004
#define MIIM_CHECKMARKS 0x0008
#define MIIM_TYPE       0x0010
#define MIIM_DATA       0x0020
#define MIIM_STRING     0x0040
#define MIIM_BITMAP     0x0080
#define MIIM_FTYPE      0x0100
#define TPM_LEFTALIGN   0x0000
#define TPM_RIGHTBUTTON 0x0002
#define TPM_NONOTIFY    0x0080
#define TPM_RETURNCMD   0x0100
#define WM_CONTEXTMENU  0x007B
#define WM_GETDLGCODE   0x0087
#define DLGC_WANTARROWS 0x0001
#define DLGC_WANTTAB    0x0002
#define DLGC_WANTALLKEYS 0x0004
#define DLGC_WANTCHARS  0x0080
#define WM_INITMENU     0x0116
#define WM_INITMENUPOPUP 0x0117
#define WM_MENUSELECT   0x011F
typedef struct {
    UINT cbSize, fMask, fType, fState, wID; HMENU hSubMenu; HBITMAP hbmpChecked, hbmpUnchecked;
    ULONG_PTR dwItemData; LPSTR dwTypeData; UINT cch; HBITMAP hbmpItem;
} MENUITEMINFOA, *LPMENUITEMINFOA;
typedef struct {
    UINT cbSize, fMask, fType, fState, wID; HMENU hSubMenu; HBITMAP hbmpChecked, hbmpUnchecked;
    ULONG_PTR dwItemData; LPWSTR dwTypeData; UINT cch; HBITMAP hbmpItem;
} MENUITEMINFOW, *LPMENUITEMINFOW;
typedef const MENUITEMINFOA *LPCMENUITEMINFOA;
typedef const MENUITEMINFOW *LPCMENUITEMINFOW;
WINUSERAPI HMENU WINAPI CreateMenu(void);
WINUSERAPI HMENU WINAPI CreatePopupMenu(void);
WINUSERAPI BOOL  WINAPI DestroyMenu(HMENU m);
WINUSERAPI BOOL  WINAPI AppendMenuA(HMENU m, UINT flags, UINT_PTR id, LPCSTR text);
WINUSERAPI BOOL  WINAPI AppendMenuW(HMENU m, UINT flags, UINT_PTR id, LPCWSTR text);
WINUSERAPI BOOL  WINAPI InsertMenuA(HMENU m, UINT pos, UINT flags, UINT_PTR id, LPCSTR text);
WINUSERAPI BOOL  WINAPI ModifyMenuA(HMENU m, UINT pos, UINT flags, UINT_PTR id, LPCSTR text);
WINUSERAPI BOOL  WINAPI DeleteMenu(HMENU m, UINT pos, UINT flags);
WINUSERAPI BOOL  WINAPI RemoveMenu(HMENU m, UINT pos, UINT flags);
WINUSERAPI BOOL  WINAPI SetMenu(HWND h, HMENU m);
WINUSERAPI HMENU WINAPI GetMenu(HWND h);
WINUSERAPI BOOL  WINAPI DrawMenuBar(HWND h);
WINUSERAPI HMENU WINAPI GetSubMenu(HMENU m, int pos);
WINUSERAPI int   WINAPI GetMenuItemCount(HMENU m);
WINUSERAPI UINT  WINAPI GetMenuItemID(HMENU m, int pos);
WINUSERAPI UINT  WINAPI GetMenuState(HMENU m, UINT id, UINT flags);
WINUSERAPI DWORD WINAPI CheckMenuItem(HMENU m, UINT id, UINT flags);
WINUSERAPI BOOL  WINAPI EnableMenuItem(HMENU m, UINT id, UINT flags);
WINUSERAPI BOOL  WINAPI CheckMenuRadioItem(HMENU m, UINT first, UINT last, UINT check, UINT flags);
WINUSERAPI BOOL  WINAPI TrackPopupMenu(HMENU m, UINT flags, int x, int y, int res, HWND h, const RECT *r);
WINUSERAPI HMENU WINAPI LoadMenuA(HINSTANCE inst, LPCSTR name);
WINUSERAPI HMENU WINAPI LoadMenuW(HINSTANCE inst, LPCWSTR name);
WINUSERAPI BOOL  WINAPI InsertMenuItemA(HMENU m, UINT item, BOOL bypos, LPCMENUITEMINFOA mi);
WINUSERAPI BOOL  WINAPI GetMenuItemInfoA(HMENU m, UINT item, BOOL bypos, LPMENUITEMINFOA mi);
WINUSERAPI BOOL  WINAPI SetMenuItemInfoA(HMENU m, UINT item, BOOL bypos, LPCMENUITEMINFOA mi);

#define FVIRTKEY  0x01
#define FNOINVERT 0x02
#define FSHIFT    0x04
#define FCONTROL  0x08
#define FALT      0x10
typedef struct { BYTE fVirt; WORD key, cmd; } ACCEL, *LPACCEL;
WINUSERAPI HACCEL WINAPI LoadAcceleratorsA(HINSTANCE inst, LPCSTR name);
WINUSERAPI HACCEL WINAPI LoadAcceleratorsW(HINSTANCE inst, LPCWSTR name);
WINUSERAPI HACCEL WINAPI CreateAcceleratorTableA(LPACCEL a, int n);
WINUSERAPI BOOL   WINAPI DestroyAcceleratorTable(HACCEL a);
WINUSERAPI int    WINAPI TranslateAcceleratorA(HWND h, HACCEL a, LPMSG m);
WINUSERAPI int    WINAPI TranslateAcceleratorW(HWND h, HACCEL a, LPMSG m);
WINUSERAPI int    WINAPI LoadStringA(HINSTANCE inst, UINT id, LPSTR buf, int n);
WINUSERAPI int    WINAPI LoadStringW(HINSTANCE inst, UINT id, LPWSTR buf, int n);

typedef INT_PTR (CALLBACK *DLGPROC)(HWND, UINT, WPARAM, LPARAM);
#define DS_SETFONT     0x40
#define DS_MODALFRAME  0x80
#define DS_CENTER      0x0800
#define DS_SHELLFONT   (DS_SETFONT | 0x0008)
#define DWLP_MSGRESULT 0
#define DWLP_DLGPROC   8
#define DWLP_USER      16
typedef struct { DWORD style, dwExtendedStyle; WORD cdit; short x, y, cx, cy; } DLGTEMPLATE, *LPDLGTEMPLATE;
typedef const DLGTEMPLATE *LPCDLGTEMPLATEA, *LPCDLGTEMPLATEW;
WINUSERAPI INT_PTR WINAPI DialogBoxParamA(HINSTANCE inst, LPCSTR name, HWND parent, DLGPROC proc, LPARAM lp);
WINUSERAPI INT_PTR WINAPI DialogBoxParamW(HINSTANCE inst, LPCWSTR name, HWND parent, DLGPROC proc, LPARAM lp);
WINUSERAPI INT_PTR WINAPI DialogBoxIndirectParamA(HINSTANCE inst, LPCDLGTEMPLATEA t, HWND parent, DLGPROC proc, LPARAM lp);
WINUSERAPI HWND    WINAPI CreateDialogParamA(HINSTANCE inst, LPCSTR name, HWND parent, DLGPROC proc, LPARAM lp);
WINUSERAPI HWND    WINAPI CreateDialogParamW(HINSTANCE inst, LPCWSTR name, HWND parent, DLGPROC proc, LPARAM lp);
WINUSERAPI BOOL    WINAPI EndDialog(HWND h, INT_PTR result);
WINUSERAPI BOOL    WINAPI IsDialogMessageA(HWND h, LPMSG m);
WINUSERAPI BOOL    WINAPI MapDialogRect(HWND h, LPRECT r);
WINUSERAPI LONG    WINAPI GetDialogBaseUnits(void);
WINUSERAPI BOOL    WINAPI CheckRadioButton(HWND h, int first, int last, int check);
#define DialogBoxA(i, n, p, f) DialogBoxParamA(i, n, p, f, 0)
#define DialogBoxW(i, n, p, f) DialogBoxParamW(i, n, p, f, 0)
#define CreateDialogA(i, n, p, f) CreateDialogParamA(i, n, p, f, 0)
#define CreateDialogW(i, n, p, f) CreateDialogParamW(i, n, p, f, 0)
#ifdef UNICODE
#define DialogBox DialogBoxW
#define DialogBoxParam DialogBoxParamW
#define LoadMenu LoadMenuW
#define LoadString LoadStringW
#define LoadAccelerators LoadAcceleratorsW
#define AppendMenu AppendMenuW
#else
#define DialogBox DialogBoxA
#define DialogBoxParam DialogBoxParamA
#define LoadMenu LoadMenuA
#define LoadString LoadStringA
#define LoadAccelerators LoadAcceleratorsA
#define AppendMenu AppendMenuA
#endif

/* ---- resources (kernel32.dll) -------------------------------------------------------- */
#define IS_INTRESOURCE(r) ((((ULONG_PTR)(r)) >> 16) == 0)
#define RT_CURSOR       MAKEINTRESOURCE(1)
#define RT_BITMAP       MAKEINTRESOURCE(2)
#define RT_ICON         MAKEINTRESOURCE(3)
#define RT_MENU         MAKEINTRESOURCE(4)
#define RT_DIALOG       MAKEINTRESOURCE(5)
#define RT_STRING       MAKEINTRESOURCE(6)
#define RT_ACCELERATOR  MAKEINTRESOURCE(9)
#define RT_RCDATA       MAKEINTRESOURCE(10)
#define ERROR_RESOURCE_NAME_NOT_FOUND 1814
WINBASEAPI HRSRC   WINAPI FindResourceA(HMODULE m, LPCSTR name, LPCSTR type);
WINBASEAPI HRSRC   WINAPI FindResourceW(HMODULE m, LPCWSTR name, LPCWSTR type);
WINBASEAPI HGLOBAL WINAPI LoadResource(HMODULE m, HRSRC r);
WINBASEAPI LPVOID  WINAPI LockResource(HGLOBAL h);
WINBASEAPI DWORD   WINAPI SizeofResource(HMODULE m, HRSRC r);

/* ---- the registry (advapi32.dll) --------------------------------------------------- */
typedef LONG LSTATUS;
typedef DWORD REGSAM;
typedef HKEY *PHKEY;
#define HKEY_CLASSES_ROOT   ((HKEY)(ULONG_PTR)0x80000000)
#define HKEY_CURRENT_USER   ((HKEY)(ULONG_PTR)0x80000001)
#define HKEY_LOCAL_MACHINE  ((HKEY)(ULONG_PTR)0x80000002)
#define HKEY_USERS          ((HKEY)(ULONG_PTR)0x80000003)
#define HKEY_CURRENT_CONFIG ((HKEY)(ULONG_PTR)0x80000005)
#define REG_NONE 0
#define REG_SZ 1
#define REG_EXPAND_SZ 2
#define REG_BINARY 3
#define REG_DWORD 4
#define REG_MULTI_SZ 7
#define REG_QWORD 11
#define REG_OPTION_NON_VOLATILE 0
#define REG_CREATED_NEW_KEY 1
#define REG_OPENED_EXISTING_KEY 2
#define KEY_QUERY_VALUE 0x0001
#define KEY_SET_VALUE 0x0002
#define KEY_READ 0x20019
#define KEY_WRITE 0x20006
#define KEY_ALL_ACCESS 0xF003F
#define RRF_RT_ANY 0xFFFF
WINADVAPI LSTATUS WINAPI RegOpenKeyExA(HKEY h, LPCSTR sub, DWORD opt, REGSAM sam, PHKEY out);
WINADVAPI LSTATUS WINAPI RegOpenKeyExW(HKEY h, LPCWSTR sub, DWORD opt, REGSAM sam, PHKEY out);
WINADVAPI LSTATUS WINAPI RegCreateKeyExA(HKEY h, LPCSTR sub, DWORD res, LPSTR cls, DWORD opt, REGSAM sam,
                                         LPSECURITY_ATTRIBUTES sa, PHKEY out, LPDWORD disp);
WINADVAPI LSTATUS WINAPI RegCreateKeyExW(HKEY h, LPCWSTR sub, DWORD res, LPWSTR cls, DWORD opt, REGSAM sam,
                                         LPSECURITY_ATTRIBUTES sa, PHKEY out, LPDWORD disp);
WINADVAPI LSTATUS WINAPI RegCloseKey(HKEY h);
WINADVAPI LSTATUS WINAPI RegQueryValueExA(HKEY h, LPCSTR name, LPDWORD res, LPDWORD type, LPBYTE data, LPDWORD cb);
WINADVAPI LSTATUS WINAPI RegQueryValueExW(HKEY h, LPCWSTR name, LPDWORD res, LPDWORD type, LPBYTE data, LPDWORD cb);
WINADVAPI LSTATUS WINAPI RegSetValueExA(HKEY h, LPCSTR name, DWORD res, DWORD type, const BYTE *data, DWORD cb);
WINADVAPI LSTATUS WINAPI RegSetValueExW(HKEY h, LPCWSTR name, DWORD res, DWORD type, const BYTE *data, DWORD cb);
WINADVAPI LSTATUS WINAPI RegDeleteValueA(HKEY h, LPCSTR name);
WINADVAPI LSTATUS WINAPI RegDeleteKeyA(HKEY h, LPCSTR sub);
WINADVAPI LSTATUS WINAPI RegDeleteTreeA(HKEY h, LPCSTR sub);
WINADVAPI LSTATUS WINAPI RegEnumKeyExA(HKEY h, DWORD index, LPSTR name, LPDWORD cch, LPDWORD res, LPSTR cls,
                                       LPDWORD ccls, PFILETIME t);
WINADVAPI LSTATUS WINAPI RegEnumValueA(HKEY h, DWORD index, LPSTR name, LPDWORD cch, LPDWORD res, LPDWORD type,
                                       LPBYTE data, LPDWORD cb);
WINADVAPI LSTATUS WINAPI RegQueryInfoKeyA(HKEY h, LPSTR cls, LPDWORD ccls, LPDWORD res, LPDWORD subkeys,
                                          LPDWORD max_sub, LPDWORD max_cls, LPDWORD values, LPDWORD max_name,
                                          LPDWORD max_data, LPDWORD sec, PFILETIME t);
WINADVAPI LSTATUS WINAPI RegGetValueA(HKEY h, LPCSTR sub, LPCSTR name, DWORD flags, LPDWORD type, PVOID data, LPDWORD cb);
WINADVAPI BOOL    WINAPI GetUserNameA(LPSTR buf, LPDWORD n);

#ifdef __cplusplus
}
#endif
