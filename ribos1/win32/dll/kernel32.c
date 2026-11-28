/* RibOS - kernel32.dll: processes, memory, files, the console, time and
 * text conversion for Windows programs, done with RibOS system calls.
 *
 * The kernel starts every Windows program in RibStartProcess (below) with
 * a description of what it loaded (ribos_pe_start_t). Programs run as one
 * thread: CreateThread fails, and the locks are there for show. */
#include "w32.h"

static ribos_pe_start_t *start;
static DWORD last_error;
static char cwd[260];                       /* the current folder, as a RibOS path */
static WCHAR cmdline_w[512];

/* ---- starting and ending --------------------------------------------------------- */

static void flush_files(void);
void w_path(const char *in, char *out, int max);

EXPORT void WINAPI ExitProcess(UINT code)
{
    flush_files();
    for (;;)
        SYS1(SYS_EXIT, code);
}

EXPORT void WINAPI RibStartProcess(ribos_pe_start_t *st)
{
    start = st;
    /* the current folder: the program's own */
    w_path(st->exe_path, cwd, sizeof cwd);
    char *slash = cwd;
    for (char *s = cwd; *s; s++)
        if (*s == '/')
            slash = s;
    *slash = 0;
    w_from_utf8(st->cmdline, -1, cmdline_w, 512);
    for (uint32_t i = 0; i < st->ninit; i++) {
        BOOL (*fn)(HINSTANCE, DWORD, LPVOID) = (BOOL (*)(HINSTANCE, DWORD, LPVOID))st->init[i].fn;
        fn((HINSTANCE)st->init[i].module, DLL_PROCESS_ATTACH, NULL);
    }
    int (*entry)(void) = (int (*)(void))st->entry;
    ExitProcess(entry());
}

EXPORT BOOL WINAPI TerminateProcess(HANDLE h, UINT code)
{
    if (h == (HANDLE)-1)
        ExitProcess(code);
    return FALSE;
}

EXPORT HANDLE WINAPI GetCurrentProcess(void) { return (HANDLE)-1; }
EXPORT ribos_pe_start_t *WINAPI RibGetStart(void) { return start; }
EXPORT HANDLE WINAPI GetCurrentThread(void) { return (HANDLE)-2; }
EXPORT DWORD WINAPI GetCurrentProcessId(void) { return start ? start->pid : 1; }
EXPORT DWORD WINAPI GetCurrentThreadId(void) { return (start ? start->pid : 1) + 1; }
EXPORT LPSTR WINAPI GetCommandLineA(void) { return start ? start->cmdline : (LPSTR) ""; }
EXPORT LPWSTR WINAPI GetCommandLineW(void) { return cmdline_w; }
EXPORT DWORD WINAPI GetLastError(void) { return last_error; }
EXPORT void WINAPI SetLastError(DWORD e) { last_error = e; }
EXPORT UINT WINAPI SetErrorMode(UINT m) { (void)m; return 0; }
EXPORT UINT WINAPI GetErrorMode(void) { return 0; }
EXPORT BOOL WINAPI IsDebuggerPresent(void) { return FALSE; }
EXPORT void WINAPI DebugBreak(void) { ExitProcess(3); }

EXPORT void WINAPI OutputDebugStringA(LPCSTR s) { (void)s; }
EXPORT void WINAPI OutputDebugStringW(LPCWSTR s) { (void)s; }

typedef LONG (WINAPI *filter_t)(void *);
static filter_t top_filter;
EXPORT filter_t WINAPI SetUnhandledExceptionFilter(filter_t f)
{
    filter_t old = top_filter;
    top_filter = f;
    return old;
}
EXPORT LONG WINAPI UnhandledExceptionFilter(void *info) { (void)info; return 1; }

EXPORT void WINAPI RaiseException(DWORD code, DWORD flags, DWORD n, const ULONG_PTR *args)
{
    char msg[160];
    w_snprintf(msg, sizeof msg, "The program raised exception 0x%08lX and has to close.", (unsigned long)code);
    SYS3(SYS_MSGBOX, "Windows program", msg, RIBOS_MB_ICONERROR);
    ExitProcess(code);
}

EXPORT BOOL WINAPI IsProcessorFeaturePresent(DWORD f) { return f == 29 || f == 30 || f == 31 || f == 34; }

EXPORT void *WINAPI EncodePointer(void *p) { return p; }
EXPORT void *WINAPI DecodePointer(void *p) { return p; }

/* ---- modules ------------------------------------------------------------------------ */

static void canonical(const char *in, char *out, int n)
{
    const char *base = in;
    for (const char *s = in; *s; s++)
        if (*s == '\\' || *s == '/')
            base = s + 1;
    int i;
    for (i = 0; base[i] && i < n - 5; i++)
        out[i] = (char)w_tolower((unsigned char)base[i]);
    out[i] = 0;
    int dot = 0;
    for (int k = 0; k < i; k++)
        dot |= out[k] == '.';
    if (!dot) {
        out[i++] = '.', out[i++] = 'd', out[i++] = 'l', out[i++] = 'l';
        out[i] = 0;
    }
    if (!w_stricmp(out, "ucrtbase.dll") || !w_stricmp(out, "msvcrt.dll"))
        w_strncpy0(out, "msvcrt.dll", n);
    char pre[20];
    w_strncpy0(pre, out, 16);
    if (!w_stricmp(pre, "api-ms-win-crt-") || (pre[9] = 0, !w_stricmp(pre, "vcruntime")))
        w_strncpy0(out, "msvcrt.dll", n);
    w_strncpy0(pre, out, 17);
    if (!w_stricmp(pre, "api-ms-win-core-") || !w_stricmp(out, "kernelbase.dll") || !w_stricmp(out, "ntdll.dll"))
        w_strncpy0(out, "kernel32.dll", n);
}

EXPORT HMODULE WINAPI GetModuleHandleA(LPCSTR name)
{
    if (!start)
        return NULL;
    if (!name)
        return (HMODULE)start->image_base;
    char c[40];
    canonical(name, c, sizeof c);
    for (uint32_t i = 0; i < start->nmods; i++)
        if (!w_stricmp(start->mods[i].name, c))
            return (HMODULE)start->mods[i].base;
    last_error = ERROR_MOD_NOT_FOUND;
    return NULL;
}

EXPORT HMODULE WINAPI GetModuleHandleW(LPCWSTR name)
{
    if (!name)
        return GetModuleHandleA(NULL);
    char n[260];
    w_to_utf8(name, -1, n, sizeof n);
    return GetModuleHandleA(n);
}

EXPORT BOOL WINAPI GetModuleHandleExW(DWORD flags, LPCWSTR name, HMODULE *out)
{
    if (flags & 4) {                        /* FROM_ADDRESS */
        uint64_t a = (uint64_t)name;
        for (uint32_t i = 0; i < start->nmods; i++)
            if (a >= start->mods[i].base && a < start->mods[i].base + start->mods[i].size) {
                *out = (HMODULE)start->mods[i].base;
                return TRUE;
            }
        *out = NULL;
        return FALSE;
    }
    *out = GetModuleHandleW(name);
    return *out != NULL;
}

static int module_index(HMODULE m)
{
    if (!m)
        return 0;
    for (uint32_t i = 0; i < start->nmods; i++)
        if (start->mods[i].base == (uint64_t)m)
            return (int)i;
    return -1;
}

EXPORT DWORD WINAPI GetModuleFileNameA(HMODULE m, LPSTR buf, DWORD n)
{
    int i = module_index(m);
    char path[300];
    if (i < 0) {
        last_error = ERROR_MOD_NOT_FOUND;
        return 0;
    }
    if (i == 0)
        w_strncpy0(path, start->exe_path, sizeof path);
    else
        w_snprintf(path, sizeof path, "C:\\Windows\\System32\\%s", start->mods[i].name);
    w_strncpy0(buf, path, n);
    int len = w_strlen(buf);
    if ((DWORD)w_strlen(path) >= n)
        last_error = ERROR_INSUFFICIENT_BUFFER;
    return len;
}

EXPORT DWORD WINAPI GetModuleFileNameW(HMODULE m, LPWSTR buf, DWORD n)
{
    char tmp[300];
    if (!GetModuleFileNameA(m, tmp, sizeof tmp))
        return 0;
    return w_from_utf8(tmp, -1, buf, n);
}

static uint32_t rd32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

EXPORT FARPROC WINAPI GetProcAddress(HMODULE m, LPCSTR name)
{
    const uint8_t *base = (const uint8_t *)m;
    if (!base) {
        last_error = ERROR_INVALID_HANDLE;
        return NULL;
    }
    const uint8_t *nt = base + rd32(base + 0x3C), *opt = nt + 24;
    uint32_t erva = rd32(opt + 112), esize = rd32(opt + 116);
    if (!erva) {
        last_error = ERROR_PROC_NOT_FOUND;
        return NULL;
    }
    const uint8_t *e = base + erva;
    uint32_t ebase = rd32(e + 16), nfuncs = rd32(e + 20), nnames = rd32(e + 24);
    const uint8_t *funcs = base + rd32(e + 28), *names = base + rd32(e + 32), *ords = base + rd32(e + 36);
    int64_t idx = -1;
    if ((uint64_t)name < 0x10000) {
        uint32_t o = (uint32_t)(uint64_t)name;
        if (o >= ebase && o - ebase < nfuncs)
            idx = o - ebase;
    } else {
        int lo = 0, hi = (int)nnames - 1;
        while (lo <= hi) {
            int mid = (lo + hi) / 2;
            const char *nm = (const char *)base + rd32(names + 4 * mid);
            const char *a = nm, *b = name;
            while (*a && *a == *b)
                a++, b++;
            int cmp = (unsigned char)*a - (unsigned char)*b;
            if (!cmp) {
                idx = ords[2 * mid] | (ords[2 * mid + 1] << 8);
                break;
            }
            if (cmp < 0)
                lo = mid + 1;
            else
                hi = mid - 1;
        }
    }
    if (idx < 0 || (uint32_t)idx >= nfuncs || !rd32(funcs + 4 * idx)) {
        last_error = ERROR_PROC_NOT_FOUND;
        return NULL;
    }
    uint32_t rva = rd32(funcs + 4 * idx);
    if (rva >= erva && rva < erva + esize) {        /* forwarded */
        char dll[64];
        const char *f = (const char *)base + rva;
        int i = 0;
        while (f[i] && f[i] != '.' && i < 59)
            dll[i] = f[i], i++;
        dll[i] = 0;
        HMODULE t = GetModuleHandleA(dll);
        return t && f[i] == '.' ? GetProcAddress(t, f + i + 1) : NULL;
    }
    return (FARPROC)(base + rva);
}

EXPORT HMODULE WINAPI LoadLibraryA(LPCSTR name)
{
    HMODULE m = GetModuleHandleA(name);
    if (!m)
        last_error = ERROR_MOD_NOT_FOUND;
    return m;
}

EXPORT HMODULE WINAPI LoadLibraryW(LPCWSTR name)
{
    char n[260];
    w_to_utf8(name, -1, n, sizeof n);
    return LoadLibraryA(n);
}

EXPORT HMODULE WINAPI LoadLibraryExA(LPCSTR name, HANDLE f, DWORD flags) { return LoadLibraryA(name); }
EXPORT HMODULE WINAPI LoadLibraryExW(LPCWSTR name, HANDLE f, DWORD flags) { return LoadLibraryW(name); }
EXPORT BOOL WINAPI FreeLibrary(HMODULE m) { return TRUE; }
EXPORT BOOL WINAPI DisableThreadLibraryCalls(HMODULE m) { return TRUE; }

EXPORT void WINAPI GetStartupInfoA(LPSTARTUPINFOA si)
{
    w_memset(si, 0, sizeof *si);
    si->cb = sizeof *si;
    si->wShowWindow = SW_SHOWDEFAULT;
    si->hStdInput = (HANDLE)(intptr_t)-10;
}

EXPORT void WINAPI GetStartupInfoW(LPSTARTUPINFOW si)
{
    w_memset(si, 0, sizeof *si);
    si->cb = sizeof *si;
    si->wShowWindow = SW_SHOWDEFAULT;
}

/* ---- the environment -------------------------------------------------------------- */

#define MAX_ENV 32
static char env_names[MAX_ENV][32], env_values[MAX_ENV][160];
static int nenv;

static void env_init(void)
{
    static const char *const defaults[][2] = {
        { "COMPUTERNAME", "RIBOS-PC" }, { "OS", "Windows_NT" }, { "PATH", "C:\\Windows\\System32;C:\\Windows" },
        { "PATHEXT", ".EXE" }, { "PROCESSOR_ARCHITECTURE", "ARM64" }, { "SystemDrive", "C:" },
        { "SystemRoot", "C:\\Windows" }, { "TEMP", "C:\\Temp" }, { "TMP", "C:\\Temp" }, { "USERNAME", "User" },
        { "USERPROFILE", "C:\\Documents" }, { "windir", "C:\\Windows" }, { "HOMEDRIVE", "C:" },
        { "HOMEPATH", "\\Documents" }, { "APPDATA", "C:\\Documents\\AppData" },
        { "LOCALAPPDATA", "C:\\Documents\\AppData" }, { "PUBLIC", "C:\\Documents" },
    };
    if (nenv)
        return;
    for (unsigned i = 0; i < sizeof defaults / sizeof defaults[0]; i++) {
        w_strncpy0(env_names[nenv], defaults[i][0], 32);
        w_strncpy0(env_values[nenv], defaults[i][1], 160);
        nenv++;
    }
}

static int env_find(const char *name)
{
    env_init();
    for (int i = 0; i < nenv; i++)
        if (!w_stricmp(env_names[i], name))
            return i;
    return -1;
}

EXPORT DWORD WINAPI GetEnvironmentVariableA(LPCSTR name, LPSTR buf, DWORD n)
{
    int i = env_find(name);
    if (i < 0) {
        last_error = ERROR_ENVVAR_NOT_FOUND;
        return 0;
    }
    DWORD len = w_strlen(env_values[i]);
    if (!buf || n <= len)
        return len + 1;
    w_strncpy0(buf, env_values[i], n);
    return len;
}

EXPORT DWORD WINAPI GetEnvironmentVariableW(LPCWSTR name, LPWSTR buf, DWORD n)
{
    char nm[64], val[160];
    w_to_utf8(name, -1, nm, sizeof nm);
    DWORD r = GetEnvironmentVariableA(nm, val, sizeof val);
    if (!r || r >= sizeof val)
        return r;
    if (!buf || n <= r)
        return r + 1;
    return w_from_utf8(val, -1, buf, n);
}

EXPORT BOOL WINAPI SetEnvironmentVariableA(LPCSTR name, LPCSTR value)
{
    int i = env_find(name);
    if (!value) {
        if (i >= 0) {
            nenv--;
            w_memcpy(env_names[i], env_names[nenv], 32);
            w_memcpy(env_values[i], env_values[nenv], 160);
        }
        return TRUE;
    }
    if (i < 0) {
        if (nenv >= MAX_ENV)
            return FALSE;
        i = nenv++;
        w_strncpy0(env_names[i], name, 32);
    }
    w_strncpy0(env_values[i], value, 160);
    return TRUE;
}

EXPORT BOOL WINAPI SetEnvironmentVariableW(LPCWSTR name, LPCWSTR value)
{
    char n[64], v[160];
    w_to_utf8(name, -1, n, sizeof n);
    if (value)
        w_to_utf8(value, -1, v, sizeof v);
    return SetEnvironmentVariableA(n, value ? v : NULL);
}

static char env_block[MAX_ENV * 200];
static WCHAR env_block_w[MAX_ENV * 200];
EXPORT LPSTR WINAPI GetEnvironmentStringsA(void)
{
    env_init();
    int o = 0;
    for (int i = 0; i < nenv; i++)
        o += w_snprintf(env_block + o, sizeof env_block - o - 2, "%s=%s", env_names[i], env_values[i]) + 1;
    env_block[o] = 0;
    return env_block;
}
EXPORT LPSTR WINAPI GetEnvironmentStrings(void) { return GetEnvironmentStringsA(); }
EXPORT LPWSTR WINAPI GetEnvironmentStringsW(void)
{
    char *a = GetEnvironmentStringsA();
    int o = 0;
    while (*a) {
        int n = w_strlen(a);
        o += w_from_utf8(a, n, env_block_w + o, MAX_ENV * 200 - o - 2) + 1;
        a += n + 1;
    }
    env_block_w[o] = 0;
    return env_block_w;
}
EXPORT BOOL WINAPI FreeEnvironmentStringsA(LPSTR s) { return TRUE; }
EXPORT BOOL WINAPI FreeEnvironmentStringsW(LPWSTR s) { return TRUE; }

EXPORT DWORD WINAPI ExpandEnvironmentStringsA(LPCSTR src, LPSTR dst, DWORD n)
{
    char out[1024];
    int o = 0;
    for (const char *s = src; *s && o < 1000;) {
        if (*s == '%') {
            const char *e = s + 1;
            while (*e && *e != '%')
                e++;
            if (*e == '%') {
                char name[64];
                int len = (int)(e - s - 1) < 63 ? (int)(e - s - 1) : 63;
                w_memcpy(name, s + 1, len);
                name[len] = 0;
                int i = env_find(name);
                if (i >= 0) {
                    for (const char *v = env_values[i]; *v && o < 1000; v++)
                        out[o++] = *v;
                    s = e + 1;
                    continue;
                }
            }
        }
        out[o++] = *s++;
    }
    out[o] = 0;
    if (dst && n > (DWORD)o)
        w_strncpy0(dst, out, n);
    return o + 1;
}

/* ---- time ------------------------------------------------------------------------ */

EXPORT void WINAPI Sleep(DWORD ms) { SYS1(SYS_SLEEP, ms == INFINITE ? 86400000u : ms); }
EXPORT DWORD WINAPI SleepEx(DWORD ms, BOOL alertable) { Sleep(ms); return 0; }
EXPORT DWORD WINAPI GetTickCount(void) { return (DWORD)SYS0(SYS_TIME_MS); }
EXPORT ULONGLONG WINAPI GetTickCount64(void) { return (ULONGLONG)(uint32_t)SYS0(SYS_TIME_MS); }
EXPORT BOOL WINAPI QueryPerformanceFrequency(LARGE_INTEGER *f) { f->QuadPart = 1000; return TRUE; }
EXPORT BOOL WINAPI QueryPerformanceCounter(LARGE_INTEGER *c)
{
    c->QuadPart = (uint32_t)SYS0(SYS_TIME_MS);
    return TRUE;
}

static int64_t days_from_civil(int y, int m, int d)     /* days since 1601-01-01 */
{
    y -= m <= 2;
    int64_t era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int64_t)doe - 719468 + 134774;     /* 1970 - 1601 = 134774 days */
}

EXPORT void WINAPI GetLocalTime(LPSYSTEMTIME t)
{
    ribos_time_t r;
    SYS1(SYS_LOCALTIME, &r);
    t->wYear = (WORD)r.year;
    t->wMonth = (WORD)r.month;
    t->wDay = (WORD)r.day;
    t->wDayOfWeek = (WORD)r.weekday;
    t->wHour = (WORD)r.hour;
    t->wMinute = (WORD)r.min;
    t->wSecond = (WORD)r.sec;
    t->wMilliseconds = (WORD)((uint32_t)SYS0(SYS_TIME_MS) % 1000);
}
EXPORT void WINAPI GetSystemTime(LPSYSTEMTIME t) { GetLocalTime(t); }

EXPORT BOOL WINAPI SystemTimeToFileTime(const SYSTEMTIME *t, LPFILETIME f)
{
    int64_t days = days_from_civil(t->wYear, t->wMonth, t->wDay);
    uint64_t v = ((uint64_t)days * 86400 + t->wHour * 3600 + t->wMinute * 60 + t->wSecond) * 10000000ULL +
                 t->wMilliseconds * 10000ULL;
    f->dwLowDateTime = (DWORD)v;
    f->dwHighDateTime = (DWORD)(v >> 32);
    return TRUE;
}

EXPORT BOOL WINAPI FileTimeToSystemTime(const FILETIME *f, LPSYSTEMTIME t)
{
    uint64_t v = f->dwLowDateTime | ((uint64_t)f->dwHighDateTime << 32);
    uint64_t secs = v / 10000000ULL;
    int64_t days = (int64_t)(secs / 86400) - 134774 + 719468;     /* to days since 0000-03-01 */
    uint32_t rem = (uint32_t)(secs % 86400);
    int64_t era = days / 146097;
    unsigned doe = (unsigned)(days - era * 146097);
    unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int y = (int)(yoe + era * 400);
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    unsigned mp = (5 * doy + 2) / 153;
    unsigned d = doy - (153 * mp + 2) / 5 + 1;
    unsigned m = mp < 10 ? mp + 3 : mp - 9;
    t->wYear = (WORD)(y + (m <= 2));
    t->wMonth = (WORD)m;
    t->wDay = (WORD)d;
    t->wDayOfWeek = (WORD)((secs / 86400 + 1) % 7);       /* 1601-01-01 was a Monday */
    t->wHour = (WORD)(rem / 3600);
    t->wMinute = (WORD)(rem / 60 % 60);
    t->wSecond = (WORD)(rem % 60);
    t->wMilliseconds = (WORD)(v / 10000 % 1000);
    return TRUE;
}

EXPORT void WINAPI GetSystemTimeAsFileTime(LPFILETIME f)
{
    SYSTEMTIME t;
    GetLocalTime(&t);
    SystemTimeToFileTime(&t, f);
}
EXPORT void WINAPI GetSystemTimePreciseAsFileTime(LPFILETIME f) { GetSystemTimeAsFileTime(f); }
EXPORT BOOL WINAPI FileTimeToLocalFileTime(const FILETIME *a, LPFILETIME b) { *b = *a; return TRUE; }
EXPORT BOOL WINAPI LocalFileTimeToFileTime(const FILETIME *a, LPFILETIME b) { *b = *a; return TRUE; }

typedef struct {
    LONG Bias; WCHAR StandardName[32]; SYSTEMTIME StandardDate; LONG StandardBias;
    WCHAR DaylightName[32]; SYSTEMTIME DaylightDate; LONG DaylightBias;
} TIME_ZONE_INFORMATION;
EXPORT DWORD WINAPI GetTimeZoneInformation(TIME_ZONE_INFORMATION *tz)
{
    w_memset(tz, 0, sizeof *tz);
    w_from_utf8("Local Time", -1, tz->StandardName, 32);
    return 0;
}

/* ---- memory ------------------------------------------------------------------------- *
 * One heap for everything, in sizes that are powers of two (16 bytes to
 * 1 MiB, each with a list of free blocks) and, above that, whole pages.
 * The memory comes from the RibOS heap (SYS_SBRK). */

typedef struct { uint64_t cap, size; } blk_t;          /* 16 bytes before each block */
#define NBINS 17                                       /* 16 << 0 .. 16 << 16 = 1 MiB */
static void *bins[NBINS];
typedef struct big { struct big *next; uint64_t cap; } big_t;
static big_t *big_free;

static void *more(uint64_t n)
{
    sl_t p = SYS1(SYS_SBRK, (sl_t)n);
    return p == -1 ? NULL : (void *)p;
}

static void *heap_alloc(SIZE_T n, BOOL zero)
{
    if (n > (1ULL << 31))
        return NULL;
    uint64_t want = n ? (n + 15) & ~15ULL : 16;
    blk_t *b = NULL;
    if (want <= (16u << (NBINS - 1))) {
        int i = 0;
        while ((16ULL << i) < want)
            i++;
        if (bins[i]) {
            b = (blk_t *)bins[i] - 1;
            bins[i] = *(void **)bins[i];
        } else {
            b = more(sizeof(blk_t) + (16ULL << i));
            if (!b)
                return NULL;
            b->cap = 16ULL << i;
        }
    } else {
        uint64_t cap = (want + 4095) & ~4095ULL;
        for (big_t **pp = &big_free; *pp; pp = &(*pp)->next)
            if ((*pp)->cap >= cap && (*pp)->cap <= cap * 2) {
                big_t *f = *pp;
                *pp = f->next;
                b = (blk_t *)f;
                b->cap = f->cap;
                break;
            }
        if (!b) {
            b = more(sizeof(blk_t) + cap);
            if (!b)
                return NULL;
            b->cap = cap;
        }
    }
    b->size = n;
    void *p = b + 1;
    if (zero)
        w_memset(p, 0, n);
    return p;
}

static void heap_free(void *p)
{
    if (!p)
        return;
    blk_t *b = (blk_t *)p - 1;
    if (b->cap <= (16u << (NBINS - 1))) {
        int i = 0;
        while ((16ULL << i) < b->cap)
            i++;
        *(void **)p = bins[i];
        bins[i] = p;
    } else {
        big_t *f = (big_t *)b;
        uint64_t cap = b->cap;
        f->cap = cap;
        f->next = big_free;
        big_free = f;
    }
}

static void *heap_realloc(void *p, SIZE_T n, BOOL zero)
{
    if (!p)
        return heap_alloc(n, zero);
    blk_t *b = (blk_t *)p - 1;
    if (n <= b->cap) {
        if (zero && n > b->size)
            w_memset((char *)p + b->size, 0, n - b->size);
        b->size = n;
        return p;
    }
    void *q = heap_alloc(n, zero);
    if (!q)
        return NULL;
    w_memcpy(q, p, b->size);
    heap_free(p);
    return q;
}

#define HEAP_HANDLE ((HANDLE)0x48454150)
EXPORT HANDLE WINAPI GetProcessHeap(void) { return HEAP_HANDLE; }
EXPORT HANDLE WINAPI HeapCreate(DWORD flags, SIZE_T initial, SIZE_T max) { return HEAP_HANDLE; }
EXPORT BOOL WINAPI HeapDestroy(HANDLE h) { return TRUE; }
EXPORT LPVOID WINAPI HeapAlloc(HANDLE h, DWORD flags, SIZE_T n)
{
    void *p = heap_alloc(n, (flags & HEAP_ZERO_MEMORY) != 0);
    if (!p)
        last_error = ERROR_NOT_ENOUGH_MEMORY;
    return p;
}
EXPORT LPVOID WINAPI HeapReAlloc(HANDLE h, DWORD flags, LPVOID p, SIZE_T n)
{
    return heap_realloc(p, n, (flags & HEAP_ZERO_MEMORY) != 0);
}
EXPORT BOOL WINAPI HeapFree(HANDLE h, DWORD flags, LPVOID p) { heap_free(p); return TRUE; }
EXPORT SIZE_T WINAPI HeapSize(HANDLE h, DWORD flags, LPCVOID p) { return p ? ((const blk_t *)p - 1)->size : (SIZE_T)-1; }
EXPORT BOOL WINAPI HeapValidate(HANDLE h, DWORD flags, LPCVOID p) { return TRUE; }
EXPORT BOOL WINAPI HeapSetInformation(HANDLE h, int cls, PVOID info, SIZE_T n) { return TRUE; }
EXPORT SIZE_T WINAPI HeapCompact(HANDLE h, DWORD flags) { return 0; }

EXPORT LPVOID WINAPI VirtualAlloc(LPVOID addr, SIZE_T n, DWORD type, DWORD protect)
{
    if (addr && (type & MEM_COMMIT) && !(type & MEM_RESERVE))
        return addr;                        /* committing reserved memory: it already is */
    uint64_t want = (n + 4095) & ~4095ULL;
    sl_t cur = SYS1(SYS_SBRK, 0);
    uint64_t pad = (65536 - ((uint64_t)cur + sizeof(blk_t)) % 65536) % 65536;
    char *p = more(pad + sizeof(blk_t) + want);
    if (!p) {
        last_error = ERROR_NOT_ENOUGH_MEMORY;
        return NULL;
    }
    blk_t *b = (blk_t *)(p + pad);
    b->cap = want;
    b->size = want;
    w_memset(b + 1, 0, want);
    return b + 1;
}
EXPORT BOOL WINAPI VirtualFree(LPVOID addr, SIZE_T n, DWORD type) { return TRUE; }
EXPORT BOOL WINAPI VirtualProtect(LPVOID addr, SIZE_T n, DWORD prot, PDWORD old)
{
    if (old)
        *old = PAGE_EXECUTE_READWRITE;
    return TRUE;
}
typedef struct {
    PVOID BaseAddress, AllocationBase; DWORD AllocationProtect; SIZE_T RegionSize; DWORD State, Protect, Type;
} MEMORY_BASIC_INFORMATION;
EXPORT SIZE_T WINAPI VirtualQuery(LPCVOID addr, MEMORY_BASIC_INFORMATION *m, SIZE_T n)
{
    w_memset(m, 0, sizeof *m);
    m->BaseAddress = (PVOID)((uint64_t)addr & ~4095ULL);
    m->AllocationBase = (PVOID)RIBOS_USER_BASE;
    m->RegionSize = 4096;
    m->State = MEM_COMMIT;
    m->Protect = m->AllocationProtect = PAGE_EXECUTE_READWRITE;
    m->Type = 0x20000;
    return sizeof *m;
}
EXPORT BOOL WINAPI FlushInstructionCache(HANDLE p, LPCVOID a, SIZE_T n) { return TRUE; }

EXPORT HGLOBAL WINAPI GlobalAlloc(UINT flags, SIZE_T n) { return heap_alloc(n, (flags & GMEM_ZEROINIT) != 0); }
EXPORT HGLOBAL WINAPI GlobalReAlloc(HGLOBAL h, SIZE_T n, UINT flags) { return heap_realloc(h, n, (flags & GMEM_ZEROINIT) != 0); }
EXPORT HGLOBAL WINAPI GlobalFree(HGLOBAL h) { heap_free(h); return NULL; }
EXPORT LPVOID WINAPI GlobalLock(HGLOBAL h) { return h; }
EXPORT BOOL WINAPI GlobalUnlock(HGLOBAL h) { return TRUE; }
EXPORT SIZE_T WINAPI GlobalSize(HGLOBAL h) { return h ? ((blk_t *)h - 1)->size : 0; }
EXPORT HLOCAL WINAPI LocalAlloc(UINT flags, SIZE_T n) { return heap_alloc(n, (flags & LMEM_ZEROINIT) != 0); }
EXPORT HLOCAL WINAPI LocalReAlloc(HLOCAL h, SIZE_T n, UINT flags) { return heap_realloc(h, n, (flags & LMEM_ZEROINIT) != 0); }
EXPORT HLOCAL WINAPI LocalFree(HLOCAL h) { heap_free(h); return NULL; }
EXPORT LPVOID WINAPI LocalLock(HLOCAL h) { return h; }
EXPORT BOOL WINAPI LocalUnlock(HLOCAL h) { return TRUE; }

EXPORT BOOL WINAPI GlobalMemoryStatusEx(LPMEMORYSTATUSEX m)
{
    w_memset(m, 0, sizeof *m);
    m->dwLength = sizeof *m;
    m->dwMemoryLoad = 30;
    m->ullTotalPhys = m->ullTotalPageFile = m->ullTotalVirtual = 512ULL << 20;
    m->ullAvailPhys = m->ullAvailPageFile = m->ullAvailVirtual = 256ULL << 20;
    return TRUE;
}

/* ---- locks, events and threads (there is only one thread) ---------------------------- */

EXPORT void WINAPI InitializeCriticalSection(LPCRITICAL_SECTION cs) { w_memset(cs, 0, sizeof *cs); }
EXPORT BOOL WINAPI InitializeCriticalSectionAndSpinCount(LPCRITICAL_SECTION cs, DWORD n) { InitializeCriticalSection(cs); return TRUE; }
EXPORT BOOL WINAPI InitializeCriticalSectionEx(LPCRITICAL_SECTION cs, DWORD n, DWORD f) { InitializeCriticalSection(cs); return TRUE; }
EXPORT void WINAPI EnterCriticalSection(LPCRITICAL_SECTION cs) { cs->RecursionCount++; }
EXPORT BOOL WINAPI TryEnterCriticalSection(LPCRITICAL_SECTION cs) { cs->RecursionCount++; return TRUE; }
EXPORT void WINAPI LeaveCriticalSection(LPCRITICAL_SECTION cs) { cs->RecursionCount--; }
EXPORT void WINAPI DeleteCriticalSection(LPCRITICAL_SECTION cs) { }
EXPORT void WINAPI InitializeSRWLock(PSRWLOCK l) { l->Ptr = 0; }
EXPORT void WINAPI AcquireSRWLockExclusive(PSRWLOCK l) { }
EXPORT void WINAPI ReleaseSRWLockExclusive(PSRWLOCK l) { }
EXPORT void WINAPI AcquireSRWLockShared(PSRWLOCK l) { }
EXPORT void WINAPI ReleaseSRWLockShared(PSRWLOCK l) { }
EXPORT BOOLEAN WINAPI TryAcquireSRWLockExclusive(PSRWLOCK l) { return TRUE; }
EXPORT void WINAPI InitializeConditionVariable(PCONDITION_VARIABLE c) { c->Ptr = 0; }
EXPORT void WINAPI WakeConditionVariable(PCONDITION_VARIABLE c) { }
EXPORT void WINAPI WakeAllConditionVariable(PCONDITION_VARIABLE c) { }
EXPORT BOOL WINAPI SleepConditionVariableSRW(PCONDITION_VARIABLE c, PSRWLOCK l, DWORD ms, ULONG f) { Sleep(ms == INFINITE ? 10 : ms); return FALSE; }
EXPORT BOOL WINAPI SleepConditionVariableCS(PCONDITION_VARIABLE c, LPCRITICAL_SECTION cs, DWORD ms) { Sleep(ms == INFINITE ? 10 : ms); return FALSE; }
typedef struct { void *Ptr; } INIT_ONCE;
EXPORT BOOL WINAPI InitOnceExecuteOnce(INIT_ONCE *once, BOOL (WINAPI *fn)(INIT_ONCE *, void *, void **), void *param, void **ctx)
{
    if (once->Ptr)
        return TRUE;
    once->Ptr = (void *)1;
    return fn(once, param, ctx);
}
EXPORT BOOL WINAPI InitOnceBeginInitialize(INIT_ONCE *once, DWORD flags, BOOL *pending, void **ctx)
{
    *pending = once->Ptr == NULL;
    return TRUE;
}
EXPORT BOOL WINAPI InitOnceComplete(INIT_ONCE *once, DWORD flags, void *ctx) { once->Ptr = (void *)1; return TRUE; }
typedef struct slist { struct slist *next; } SLIST_ENTRY;
typedef union { struct { SLIST_ENTRY *next; uint64_t depth; }; } SLIST_HEADER;
EXPORT void WINAPI InitializeSListHead(SLIST_HEADER *h) { w_memset(h, 0, sizeof *h); }
EXPORT SLIST_ENTRY *WINAPI InterlockedPushEntrySList(SLIST_HEADER *h, SLIST_ENTRY *e)
{
    SLIST_ENTRY *old = h->next;
    e->next = old;
    h->next = e;
    h->depth++;
    return old;
}
EXPORT SLIST_ENTRY *WINAPI InterlockedPopEntrySList(SLIST_HEADER *h)
{
    SLIST_ENTRY *e = h->next;
    if (e) {
        h->next = e->next;
        h->depth--;
    }
    return e;
}
EXPORT SLIST_ENTRY *WINAPI InterlockedFlushSList(SLIST_HEADER *h)
{
    SLIST_ENTRY *e = h->next;
    h->next = NULL;
    h->depth = 0;
    return e;
}

/* handles: files, searches, events */
enum { H_FREE, H_FILE, H_FIND, H_EVENT, H_MUTEX, H_PROCESS };
typedef struct {
    int type;
    char path[260];
    char *data;
    uint32_t size, cap, pos;
    BOOL write, dirty;
    BOOL signaled, manual;
    char *list;                         /* a search: names, one per line */
    int lpos;
    char pattern[64], dir[260];
} hobj_t;
#define MAX_HANDLES 64
static hobj_t handles[MAX_HANDLES];
#define H_BASE 0x1000
#define STDIN_H  ((HANDLE)0x10)
#define STDOUT_H ((HANDLE)0x14)
#define STDERR_H ((HANDLE)0x18)

static hobj_t *hget(HANDLE h, int type)
{
    uint64_t v = (uint64_t)h;
    if (v < H_BASE || (v - H_BASE) / 4 >= MAX_HANDLES || (v & 3))
        return NULL;
    hobj_t *o = &handles[(v - H_BASE) / 4];
    return o->type == type || (type == -1 && o->type) ? o : NULL;
}

static HANDLE hnew(int type, hobj_t **out)
{
    for (int i = 0; i < MAX_HANDLES; i++)
        if (!handles[i].type) {
            w_memset(&handles[i], 0, sizeof handles[i]);
            handles[i].type = type;
            *out = &handles[i];
            return (HANDLE)(uint64_t)(H_BASE + 4 * i);
        }
    *out = NULL;
    return NULL;
}

EXPORT HANDLE WINAPI CreateThread(LPSECURITY_ATTRIBUTES sa, SIZE_T stack, LPTHREAD_START_ROUTINE fn, LPVOID arg,
                                  DWORD flags, LPDWORD id)
{
    last_error = ERROR_NOT_SUPPORTED;
    return NULL;
}

EXPORT HANDLE WINAPI CreateEventA(LPSECURITY_ATTRIBUTES sa, BOOL manual, BOOL initial, LPCSTR name)
{
    hobj_t *o;
    HANDLE h = hnew(H_EVENT, &o);
    if (o) {
        o->manual = manual;
        o->signaled = initial;
    }
    return h;
}
EXPORT HANDLE WINAPI CreateEventW(LPSECURITY_ATTRIBUTES sa, BOOL manual, BOOL initial, LPCWSTR name)
{
    return CreateEventA(sa, manual, initial, NULL);
}
EXPORT HANDLE WINAPI CreateEventExW(LPSECURITY_ATTRIBUTES sa, LPCWSTR name, DWORD flags, DWORD access)
{
    return CreateEventA(sa, (flags & 1) != 0, (flags & 2) != 0, NULL);
}
EXPORT BOOL WINAPI SetEvent(HANDLE h) { hobj_t *o = hget(h, H_EVENT); if (o) o->signaled = TRUE; return o != NULL; }
EXPORT BOOL WINAPI ResetEvent(HANDLE h) { hobj_t *o = hget(h, H_EVENT); if (o) o->signaled = FALSE; return o != NULL; }
EXPORT HANDLE WINAPI CreateMutexA(LPSECURITY_ATTRIBUTES sa, BOOL owner, LPCSTR name)
{
    hobj_t *o;
    return hnew(H_MUTEX, &o);
}
EXPORT HANDLE WINAPI CreateMutexW(LPSECURITY_ATTRIBUTES sa, BOOL owner, LPCWSTR name) { return CreateMutexA(sa, owner, NULL); }
EXPORT BOOL WINAPI ReleaseMutex(HANDLE h) { return TRUE; }
EXPORT HANDLE WINAPI CreateSemaphoreA(LPSECURITY_ATTRIBUTES sa, LONG init, LONG max, LPCSTR name)
{
    hobj_t *o;
    return hnew(H_MUTEX, &o);
}
EXPORT HANDLE WINAPI CreateSemaphoreW(LPSECURITY_ATTRIBUTES sa, LONG init, LONG max, LPCWSTR name) { return CreateSemaphoreA(sa, init, max, NULL); }
EXPORT BOOL WINAPI ReleaseSemaphore(HANDLE h, LONG n, LPLONG prev) { return TRUE; }

EXPORT DWORD WINAPI WaitForSingleObject(HANDLE h, DWORD ms)
{
    hobj_t *o = hget(h, H_EVENT);
    if (!o)
        return hget(h, -1) ? WAIT_OBJECT_0 : WAIT_FAILED;
    if (o->signaled) {
        if (!o->manual)
            o->signaled = FALSE;
        return WAIT_OBJECT_0;
    }
    Sleep(ms == INFINITE ? 50 : ms);        /* nothing else can set it */
    return WAIT_TIMEOUT;
}
EXPORT DWORD WINAPI WaitForSingleObjectEx(HANDLE h, DWORD ms, BOOL a) { return WaitForSingleObject(h, ms); }
EXPORT DWORD WINAPI WaitForMultipleObjects(DWORD n, const HANDLE *h, BOOL all, DWORD ms)
{
    for (DWORD i = 0; i < n; i++)
        if (WaitForSingleObject(h[i], 0) == WAIT_OBJECT_0)
            return WAIT_OBJECT_0 + i;
    Sleep(ms == INFINITE ? 50 : ms);
    return WAIT_TIMEOUT;
}

static LPVOID tls_slots[128];
static BOOL tls_used[128];
EXPORT DWORD WINAPI TlsAlloc(void)
{
    for (int i = 0; i < 128; i++)
        if (!tls_used[i]) {
            tls_used[i] = TRUE;
            tls_slots[i] = NULL;
            return i;
        }
    return TLS_OUT_OF_INDEXES;
}
EXPORT BOOL WINAPI TlsFree(DWORD i) { if (i < 128) tls_used[i] = FALSE; return i < 128; }
EXPORT LPVOID WINAPI TlsGetValue(DWORD i) { last_error = 0; return i < 128 ? tls_slots[i] : NULL; }
EXPORT BOOL WINAPI TlsSetValue(DWORD i, LPVOID v) { if (i >= 128) return FALSE; tls_slots[i] = v; return TRUE; }
EXPORT DWORD WINAPI FlsAlloc(void *cb) { return TlsAlloc(); }
EXPORT BOOL WINAPI FlsFree(DWORD i) { return TlsFree(i); }
EXPORT LPVOID WINAPI FlsGetValue(DWORD i) { return TlsGetValue(i); }
EXPORT BOOL WINAPI FlsSetValue(DWORD i, LPVOID v) { return TlsSetValue(i, v); }

/* ---- paths --------------------------------------------------------------------------- */

/* a Windows path ("C:\Program Files\x", "..\y", "z.txt") as a RibOS path */
void w_path(const char *in, char *out, int max)
{
    char tmp[600];
    int n = 0;
    const char *s = in;
    if (s[0] && s[1] == ':')
        s += 2;
    if (s[0] == '\\' && s[1] == '\\' && s[2] == '?' && s[3] == '\\')
        s += 4, s += (s[0] && s[1] == ':') ? 2 : 0;
    if (*s != '\\' && *s != '/') {
        for (const char *c = cwd; *c && n < 300; c++)
            tmp[n++] = *c;
        if (n)
            tmp[n++] = '/';
    }
    for (; *s && n < 590; s++)
        tmp[n++] = *s == '\\' ? '/' : *s;
    tmp[n] = 0;
    /* fold "." and ".." */
    int o = 0;
    char *p = tmp;
    while (*p) {
        while (*p == '/')
            p++;
        char *e = p;
        while (*e && *e != '/')
            e++;
        int len = (int)(e - p);
        if (len == 1 && p[0] == '.') {
        } else if (len == 2 && p[0] == '.' && p[1] == '.') {
            while (o > 0 && out[o - 1] != '/')
                o--;
            if (o > 0)
                o--;
        } else if (len) {
            if (o && o < max - 1)
                out[o++] = '/';
            for (int i = 0; i < len && o < max - 1; i++)
                out[o++] = p[i];
        }
        p = e;
    }
    while (o > 0 && out[o - 1] == ' ')
        o--;
    out[o] = 0;
}

static void win_path(const char *rib, char *out, int n)
{
    w_snprintf(out, n, "C:\\%s", rib);
    for (char *s = out; *s; s++)
        if (*s == '/')
            *s = '\\';
}

EXPORT DWORD WINAPI GetCurrentDirectoryA(DWORD n, LPSTR buf)
{
    char w[300];
    win_path(cwd, w, sizeof w);
    DWORD len = w_strlen(w);
    if (!buf || n <= len)
        return len + 1;
    w_strncpy0(buf, w, n);
    return len;
}

EXPORT DWORD WINAPI GetCurrentDirectoryW(DWORD n, LPWSTR buf)
{
    char w[300];
    GetCurrentDirectoryA(sizeof w, w);
    DWORD len = w_strlen(w);
    if (!buf || n <= len)
        return len + 1;
    return w_from_utf8(w, -1, buf, n);
}

EXPORT BOOL WINAPI SetCurrentDirectoryA(LPCSTR path)
{
    char p[260];
    w_path(path, p, sizeof p);
    if (SYS1(SYS_FILE_SIZE, p) != -2) {
        last_error = ERROR_PATH_NOT_FOUND;
        return FALSE;
    }
    w_strncpy0(cwd, p, sizeof cwd);
    return TRUE;
}

EXPORT BOOL WINAPI SetCurrentDirectoryW(LPCWSTR path)
{
    char p[260];
    w_to_utf8(path, -1, p, sizeof p);
    return SetCurrentDirectoryA(p);
}

EXPORT DWORD WINAPI GetFullPathNameA(LPCSTR name, DWORD n, LPSTR buf, LPSTR *file)
{
    char p[260], w[300];
    w_path(name, p, sizeof p);
    win_path(p, w, sizeof w);
    DWORD len = w_strlen(w);
    if (!buf || n <= len)
        return len + 1;
    w_strncpy0(buf, w, n);
    if (file) {
        *file = buf;
        for (char *s = buf; *s; s++)
            if (*s == '\\')
                *file = s + 1;
    }
    return len;
}

EXPORT DWORD WINAPI GetFullPathNameW(LPCWSTR name, DWORD n, LPWSTR buf, LPWSTR *file)
{
    char a[260], w[300];
    w_to_utf8(name, -1, a, sizeof a);
    DWORD len = GetFullPathNameA(a, sizeof w, w, NULL);
    if (!buf || n <= len)
        return len + 1;
    w_from_utf8(w, -1, buf, n);
    if (file) {
        *file = buf;
        for (WCHAR *s = buf; *s; s++)
            if (*s == '\\')
                *file = s + 1;
    }
    return len;
}

static DWORD put_str(const char *s, LPSTR buf, DWORD n)
{
    DWORD len = w_strlen(s);
    if (!buf || n <= len)
        return len + 1;
    w_strncpy0(buf, s, n);
    return len;
}
static DWORD put_wstr(const char *s, LPWSTR buf, DWORD n)
{
    DWORD len = w_strlen(s);
    if (!buf || n <= len)
        return len + 1;
    return w_from_utf8(s, -1, buf, n);
}
EXPORT UINT WINAPI GetSystemDirectoryA(LPSTR b, UINT n) { return put_str("C:\\Windows\\System32", b, n); }
EXPORT UINT WINAPI GetSystemDirectoryW(LPWSTR b, UINT n) { return put_wstr("C:\\Windows\\System32", b, n); }
EXPORT UINT WINAPI GetWindowsDirectoryA(LPSTR b, UINT n) { return put_str("C:\\Windows", b, n); }
EXPORT UINT WINAPI GetWindowsDirectoryW(LPWSTR b, UINT n) { return put_wstr("C:\\Windows", b, n); }
EXPORT UINT WINAPI GetSystemWindowsDirectoryW(LPWSTR b, UINT n) { return put_wstr("C:\\Windows", b, n); }
EXPORT DWORD WINAPI GetTempPathA(DWORD n, LPSTR b) { SYS1(SYS_MKDIR, "Temp"); return put_str("C:\\Temp\\", b, n); }
EXPORT DWORD WINAPI GetTempPathW(DWORD n, LPWSTR b) { SYS1(SYS_MKDIR, "Temp"); return put_wstr("C:\\Temp\\", b, n); }
EXPORT DWORD WINAPI GetLogicalDrives(void) { return 1u << 2; }
EXPORT UINT WINAPI GetDriveTypeA(LPCSTR root) { return 3; }
EXPORT UINT WINAPI GetDriveTypeW(LPCWSTR root) { return 3; }
EXPORT BOOL WINAPI GetDiskFreeSpaceExA(LPCSTR d, PULARGE_INTEGER a, PULARGE_INTEGER t, PULARGE_INTEGER f)
{
    if (a) a->QuadPart = 64ULL << 20;
    if (t) t->QuadPart = 256ULL << 20;
    if (f) f->QuadPart = 64ULL << 20;
    return TRUE;
}
EXPORT BOOL WINAPI GetDiskFreeSpaceExW(LPCWSTR d, PULARGE_INTEGER a, PULARGE_INTEGER t, PULARGE_INTEGER f)
{
    return GetDiskFreeSpaceExA(NULL, a, t, f);
}

/* ---- files ----------------------------------------------------------------------------- *
 * A file is read into memory when it is opened and written back when it
 * is closed (or flushed). The console is stdin, stdout and stderr. */

static BOOL is_console(HANDLE h) { return h == STDIN_H || h == STDOUT_H || h == STDERR_H; }

EXPORT HANDLE WINAPI GetStdHandle(DWORD which)
{
    if (which == STD_INPUT_HANDLE) return STDIN_H;
    if (which == STD_OUTPUT_HANDLE) return STDOUT_H;
    if (which == STD_ERROR_HANDLE) return STDERR_H;
    return INVALID_HANDLE_VALUE;
}
EXPORT BOOL WINAPI SetStdHandle(DWORD which, HANDLE h) { return TRUE; }

static BOOL file_flush(hobj_t *o)
{
    if (!o->dirty)
        return TRUE;
    o->dirty = FALSE;
    return SYS3(SYS_FILE_WRITE, o->path, o->data, o->size) == 0;
}

static void flush_files(void)
{
    for (int i = 0; i < MAX_HANDLES; i++)
        if (handles[i].type == H_FILE)
            file_flush(&handles[i]);
}

EXPORT HANDLE WINAPI CreateFileA(LPCSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp,
                                 DWORD flags, HANDLE tmpl)
{
    if (!w_stricmp(path, "CONOUT$") || !w_stricmp(path, "CON"))
        return STDOUT_H;
    if (!w_stricmp(path, "CONIN$"))
        return STDIN_H;
    if (!w_stricmp(path, "NUL")) {
        hobj_t *o;
        HANDLE h = hnew(H_FILE, &o);
        if (o)
            o->path[0] = 0;
        return h ? h : INVALID_HANDLE_VALUE;
    }
    char p[260];
    w_path(path, p, sizeof p);
    sl_t size = SYS1(SYS_FILE_SIZE, p);
    if (size == -2) {
        last_error = ERROR_ACCESS_DENIED;
        return INVALID_HANDLE_VALUE;
    }
    BOOL exists = size >= 0;
    if ((disp == OPEN_EXISTING || disp == TRUNCATE_EXISTING) && !exists) {
        last_error = ERROR_FILE_NOT_FOUND;
        return INVALID_HANDLE_VALUE;
    }
    if (disp == CREATE_NEW && exists) {
        last_error = ERROR_FILE_EXISTS;
        return INVALID_HANDLE_VALUE;
    }
    hobj_t *o;
    HANDLE h = hnew(H_FILE, &o);
    if (!h) {
        last_error = ERROR_NOT_ENOUGH_MEMORY;
        return INVALID_HANDLE_VALUE;
    }
    w_strncpy0(o->path, p, sizeof o->path);
    o->write = (access & (GENERIC_WRITE | 0x10000000 | 2)) != 0;
    BOOL truncate = disp == CREATE_ALWAYS || disp == TRUNCATE_EXISTING;
    if (exists && !truncate && size > 0) {
        o->data = heap_alloc(size, FALSE);
        if (!o->data) {
            o->type = H_FREE;
            last_error = ERROR_NOT_ENOUGH_MEMORY;
            return INVALID_HANDLE_VALUE;
        }
        o->size = o->cap = (uint32_t)SYS3(SYS_FILE_READ, p, o->data, size);
    }
    if (!exists || truncate) {
        o->dirty = TRUE;                    /* create it */
        file_flush(o);
    }
    last_error = (exists && (disp == OPEN_ALWAYS || disp == CREATE_ALWAYS)) ? ERROR_ALREADY_EXISTS : 0;
    return h;
}

EXPORT HANDLE WINAPI CreateFileW(LPCWSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp,
                                 DWORD flags, HANDLE tmpl)
{
    char p[260];
    w_to_utf8(path, -1, p, sizeof p);
    return CreateFileA(p, access, share, sa, disp, flags, tmpl);
}

EXPORT BOOL WINAPI CloseHandle(HANDLE h)
{
    if (is_console(h) || h == (HANDLE)-1 || h == (HANDLE)-2)
        return TRUE;
    hobj_t *o = hget(h, -1);
    if (!o) {
        last_error = ERROR_INVALID_HANDLE;
        return FALSE;
    }
    if (o->type == H_FILE && o->path[0])
        file_flush(o);
    heap_free(o->data);
    heap_free(o->list);
    o->type = H_FREE;
    return TRUE;
}

EXPORT BOOL WINAPI FlushFileBuffers(HANDLE h)
{
    hobj_t *o = hget(h, H_FILE);
    return is_console(h) || (o && (!o->path[0] || file_flush(o)));
}

static BOOL console_write(const char *s, DWORD n)
{
    char buf[256];
    int k = 0;
    for (DWORD i = 0; i < n; i++) {
        if (s[i] == '\r')
            continue;
        buf[k++] = s[i];
        if (k == sizeof buf) {
            SYS3(SYS_WRITE, 1, buf, k);
            k = 0;
        }
    }
    if (k)
        SYS3(SYS_WRITE, 1, buf, k);
    return TRUE;
}

/* a line typed in the console, ending "\r\n" as on Windows */
static char in_buf[512];
static int in_len, in_pos;
static DWORD console_read(char *buf, DWORD n)
{
    if (in_pos >= in_len) {
        sl_t r = SYS3(SYS_READ, 0, in_buf, sizeof in_buf - 2);
        if (r <= 0)
            return 0;
        in_len = (int)r;
        in_pos = 0;
        if (in_buf[in_len - 1] == '\n') {
            in_buf[in_len - 1] = '\r';
            in_buf[in_len++] = '\n';
        }
    }
    DWORD k = 0;
    while (k < n && in_pos < in_len)
        buf[k++] = in_buf[in_pos++];
    return k;
}

EXPORT BOOL WINAPI WriteFile(HANDLE h, LPCVOID buf, DWORD n, LPDWORD written, LPVOID ov)
{
    if (written)
        *written = 0;
    if (is_console(h)) {
        console_write(buf, n);
        if (written)
            *written = n;
        return TRUE;
    }
    hobj_t *o = hget(h, H_FILE);
    if (!o) {
        last_error = ERROR_INVALID_HANDLE;
        return FALSE;
    }
    if (!o->path[0]) {                      /* NUL */
        if (written)
            *written = n;
        return TRUE;
    }
    if (!o->write) {
        last_error = ERROR_ACCESS_DENIED;
        return FALSE;
    }
    uint64_t end = (uint64_t)o->pos + n;
    if (end > o->cap) {
        uint32_t cap = o->cap ? o->cap : 4096;
        while (cap < end)
            cap *= 2;
        char *d = heap_realloc(o->data, cap, FALSE);
        if (!d) {
            last_error = ERROR_NOT_ENOUGH_MEMORY;
            return FALSE;
        }
        o->data = d;
        o->cap = cap;
    }
    if (o->pos > o->size)
        w_memset(o->data + o->size, 0, o->pos - o->size);
    w_memcpy(o->data + o->pos, buf, n);
    o->pos += n;
    if (o->pos > o->size)
        o->size = o->pos;
    o->dirty = TRUE;
    if (written)
        *written = n;
    return TRUE;
}

EXPORT BOOL WINAPI ReadFile(HANDLE h, LPVOID buf, DWORD n, LPDWORD got, LPVOID ov)
{
    if (got)
        *got = 0;
    if (h == STDIN_H) {
        DWORD k = console_read(buf, n);
        if (got)
            *got = k;
        return TRUE;
    }
    hobj_t *o = hget(h, H_FILE);
    if (!o) {
        last_error = ERROR_INVALID_HANDLE;
        return FALSE;
    }
    DWORD k = o->pos < o->size ? (o->size - o->pos < n ? o->size - o->pos : n) : 0;
    if (k)
        w_memcpy(buf, o->data + o->pos, k);
    o->pos += k;
    if (got)
        *got = k;
    return TRUE;
}

EXPORT BOOL WINAPI WriteConsoleA(HANDLE h, const void *buf, DWORD n, LPDWORD written, LPVOID r)
{
    console_write(buf, n);
    if (written)
        *written = n;
    return TRUE;
}

EXPORT BOOL WINAPI WriteConsoleW(HANDLE h, const void *buf, DWORD n, LPDWORD written, LPVOID r)
{
    const WCHAR *w = buf;
    for (DWORD i = 0; i < n; i += 64) {
        char tmp[64 * 3 + 1];
        int k = w_to_utf8(w + i, n - i > 64 ? 64 : (int)(n - i), tmp, sizeof tmp);
        console_write(tmp, k);
    }
    if (written)
        *written = n;
    return TRUE;
}

EXPORT BOOL WINAPI ReadConsoleA(HANDLE h, LPVOID buf, DWORD n, LPDWORD got, LPVOID c)
{
    DWORD k = console_read(buf, n);
    if (got)
        *got = k;
    return TRUE;
}

EXPORT BOOL WINAPI ReadConsoleW(HANDLE h, LPVOID buf, DWORD n, LPDWORD got, LPVOID c)
{
    char tmp[512];
    DWORD k = console_read(tmp, n < sizeof tmp ? n : sizeof tmp);
    int m = w_from_utf8(tmp, k, buf, n + 1);
    if (got)
        *got = m;
    return TRUE;
}

EXPORT BOOL WINAPI GetConsoleMode(HANDLE h, LPDWORD mode) { if (mode) *mode = 3; return is_console(h); }
EXPORT BOOL WINAPI SetConsoleMode(HANDLE h, DWORD mode) { return TRUE; }
EXPORT UINT WINAPI GetConsoleCP(void) { return CP_UTF8; }
EXPORT UINT WINAPI GetConsoleOutputCP(void) { return CP_UTF8; }
EXPORT BOOL WINAPI SetConsoleCP(UINT cp) { return TRUE; }
EXPORT BOOL WINAPI SetConsoleOutputCP(UINT cp) { return TRUE; }
EXPORT BOOL WINAPI SetConsoleTitleA(LPCSTR t) { return TRUE; }
EXPORT BOOL WINAPI SetConsoleTitleW(LPCWSTR t) { return TRUE; }
EXPORT BOOL WINAPI SetConsoleTextAttribute(HANDLE h, WORD a) { return TRUE; }
EXPORT BOOL WINAPI SetConsoleCtrlHandler(void *fn, BOOL add) { return TRUE; }
EXPORT BOOL WINAPI AllocConsole(void) { return TRUE; }
EXPORT BOOL WINAPI FreeConsole(void) { return TRUE; }
EXPORT HWND WINAPI GetConsoleWindow(void) { return NULL; }
EXPORT BOOL WINAPI FlushConsoleInputBuffer(HANDLE h) { return TRUE; }

EXPORT DWORD WINAPI GetFileType(HANDLE h)
{
    if (is_console(h))
        return FILE_TYPE_CHAR;
    return hget(h, H_FILE) ? FILE_TYPE_DISK : FILE_TYPE_UNKNOWN;
}

EXPORT DWORD WINAPI GetFileSize(HANDLE h, LPDWORD high)
{
    hobj_t *o = hget(h, H_FILE);
    if (high)
        *high = 0;
    if (!o) {
        last_error = ERROR_INVALID_HANDLE;
        return INVALID_FILE_SIZE;
    }
    return o->size;
}

EXPORT BOOL WINAPI GetFileSizeEx(HANDLE h, PLARGE_INTEGER size)
{
    hobj_t *o = hget(h, H_FILE);
    if (!o)
        return FALSE;
    size->QuadPart = o->size;
    return TRUE;
}

EXPORT BOOL WINAPI SetFilePointerEx(HANDLE h, LARGE_INTEGER dist, PLARGE_INTEGER newpos, DWORD how)
{
    hobj_t *o = hget(h, H_FILE);
    if (!o) {
        last_error = ERROR_INVALID_HANDLE;
        return FALSE;
    }
    int64_t base = how == FILE_BEGIN ? 0 : how == FILE_CURRENT ? (int64_t)o->pos : (int64_t)o->size;
    int64_t p = base + dist.QuadPart;
    if (p < 0 || p > 0x7FFFFFFF) {
        last_error = ERROR_INVALID_PARAMETER;
        return FALSE;
    }
    o->pos = (uint32_t)p;
    if (newpos)
        newpos->QuadPart = p;
    return TRUE;
}

EXPORT DWORD WINAPI SetFilePointer(HANDLE h, LONG dist, PLONG high, DWORD how)
{
    LARGE_INTEGER d, n;
    d.QuadPart = high ? (((int64_t)*high) << 32) | (uint32_t)dist : dist;
    if (!SetFilePointerEx(h, d, &n, how))
        return INVALID_SET_FILE_POINTER;
    if (high)
        *high = 0;
    return (DWORD)n.QuadPart;
}

EXPORT BOOL WINAPI SetEndOfFile(HANDLE h)
{
    hobj_t *o = hget(h, H_FILE);
    if (!o)
        return FALSE;
    if (o->pos > o->cap) {
        LARGE_INTEGER z = { 0 };
        DWORD w;
        uint32_t pos = o->pos;
        o->pos = o->size;
        char zero = 0;
        while (o->pos < pos)
            WriteFile(h, &zero, 1, &w, NULL);
        (void)z;
    }
    o->size = o->pos;
    o->dirty = TRUE;
    return TRUE;
}

typedef struct {
    DWORD dwFileAttributes; FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime;
    DWORD dwVolumeSerialNumber, nFileSizeHigh, nFileSizeLow, nNumberOfLinks, nFileIndexHigh, nFileIndexLow;
} BY_HANDLE_FILE_INFORMATION;
EXPORT BOOL WINAPI GetFileInformationByHandle(HANDLE h, BY_HANDLE_FILE_INFORMATION *fi)
{
    hobj_t *o = hget(h, H_FILE);
    if (!o)
        return FALSE;
    w_memset(fi, 0, sizeof *fi);
    fi->dwFileAttributes = FILE_ATTRIBUTE_ARCHIVE;
    fi->nFileSizeLow = o->size;
    fi->nNumberOfLinks = 1;
    GetSystemTimeAsFileTime(&fi->ftLastWriteTime);
    fi->ftCreationTime = fi->ftLastAccessTime = fi->ftLastWriteTime;
    return TRUE;
}
EXPORT BOOL WINAPI GetFileTime(HANDLE h, LPFILETIME c, LPFILETIME a, LPFILETIME w)
{
    FILETIME t;
    GetSystemTimeAsFileTime(&t);
    if (c) *c = t;
    if (a) *a = t;
    if (w) *w = t;
    return TRUE;
}
EXPORT BOOL WINAPI SetFileTime(HANDLE h, const FILETIME *c, const FILETIME *a, const FILETIME *w) { return TRUE; }

EXPORT BOOL WINAPI DeleteFileA(LPCSTR path)
{
    char p[260];
    w_path(path, p, sizeof p);
    if (SYS1(SYS_FILE_DELETE, p) != 0) {
        last_error = ERROR_FILE_NOT_FOUND;
        return FALSE;
    }
    return TRUE;
}
EXPORT BOOL WINAPI DeleteFileW(LPCWSTR path)
{
    char p[260];
    w_to_utf8(path, -1, p, sizeof p);
    return DeleteFileA(p);
}
EXPORT BOOL WINAPI RemoveDirectoryA(LPCSTR path) { return DeleteFileA(path); }
EXPORT BOOL WINAPI RemoveDirectoryW(LPCWSTR path) { return DeleteFileW(path); }

EXPORT BOOL WINAPI CreateDirectoryA(LPCSTR path, LPSECURITY_ATTRIBUTES sa)
{
    char p[260];
    w_path(path, p, sizeof p);
    if (SYS1(SYS_FILE_SIZE, p) != -1) {
        last_error = ERROR_ALREADY_EXISTS;
        return FALSE;
    }
    return SYS1(SYS_MKDIR, p) == 0;
}
EXPORT BOOL WINAPI CreateDirectoryW(LPCWSTR path, LPSECURITY_ATTRIBUTES sa)
{
    char p[260];
    w_to_utf8(path, -1, p, sizeof p);
    return CreateDirectoryA(p, sa);
}

EXPORT BOOL WINAPI CopyFileA(LPCSTR from, LPCSTR to, BOOL fail_if_exists)
{
    char a[260], b[260];
    w_path(from, a, sizeof a);
    w_path(to, b, sizeof b);
    sl_t size = SYS1(SYS_FILE_SIZE, a);
    if (size < 0) {
        last_error = ERROR_FILE_NOT_FOUND;
        return FALSE;
    }
    if (fail_if_exists && SYS1(SYS_FILE_SIZE, b) != -1) {
        last_error = ERROR_FILE_EXISTS;
        return FALSE;
    }
    char *d = heap_alloc(size ? size : 1, FALSE);
    if (!d)
        return FALSE;
    sl_t n = SYS3(SYS_FILE_READ, a, d, size);
    BOOL ok = n >= 0 && SYS3(SYS_FILE_WRITE, b, d, n) == 0;
    heap_free(d);
    return ok;
}
EXPORT BOOL WINAPI CopyFileW(LPCWSTR from, LPCWSTR to, BOOL f)
{
    char a[260], b[260];
    w_to_utf8(from, -1, a, sizeof a);
    w_to_utf8(to, -1, b, sizeof b);
    return CopyFileA(a, b, f);
}

EXPORT DWORD WINAPI GetFileAttributesA(LPCSTR path)
{
    char p[260];
    w_path(path, p, sizeof p);
    sl_t size = SYS1(SYS_FILE_SIZE, p);
    if (size == -1) {
        last_error = ERROR_FILE_NOT_FOUND;
        return INVALID_FILE_ATTRIBUTES;
    }
    return size == -2 ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_ARCHIVE;
}
EXPORT DWORD WINAPI GetFileAttributesW(LPCWSTR path)
{
    char p[260];
    w_to_utf8(path, -1, p, sizeof p);
    return GetFileAttributesA(p);
}
EXPORT BOOL WINAPI SetFileAttributesA(LPCSTR p, DWORD a) { return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES; }
EXPORT BOOL WINAPI SetFileAttributesW(LPCWSTR p, DWORD a) { return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }

typedef struct {
    DWORD dwFileAttributes; FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime; DWORD nFileSizeHigh, nFileSizeLow;
} WIN32_FILE_ATTRIBUTE_DATA;
EXPORT BOOL WINAPI GetFileAttributesExA(LPCSTR path, int level, LPVOID out)
{
    char p[260];
    w_path(path, p, sizeof p);
    sl_t size = SYS1(SYS_FILE_SIZE, p);
    if (size == -1) {
        last_error = ERROR_FILE_NOT_FOUND;
        return FALSE;
    }
    WIN32_FILE_ATTRIBUTE_DATA *d = out;
    w_memset(d, 0, sizeof *d);
    d->dwFileAttributes = size == -2 ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_ARCHIVE;
    d->nFileSizeLow = size > 0 ? (DWORD)size : 0;
    GetSystemTimeAsFileTime(&d->ftLastWriteTime);
    d->ftCreationTime = d->ftLastAccessTime = d->ftLastWriteTime;
    return TRUE;
}
EXPORT BOOL WINAPI GetFileAttributesExW(LPCWSTR path, int level, LPVOID out)
{
    char p[260];
    w_to_utf8(path, -1, p, sizeof p);
    return GetFileAttributesExA(p, level, out);
}

/* searching folders: "dir\*.txt" */
static BOOL wild(const char *pat, const char *s)
{
    if (!*pat)
        return !*s;
    if (*pat == '*')
        return wild(pat + 1, s) || (*s && wild(pat, s + 1));
    if (!*s)
        return FALSE;
    if (*pat != '?' && w_tolower((unsigned char)*pat) != w_tolower((unsigned char)*s))
        return FALSE;
    return wild(pat + 1, s + 1);
}

static BOOL find_next(hobj_t *o, LPWIN32_FIND_DATAA fd)
{
    while (o->list && o->list[o->lpos]) {
        char name[260];
        int n = 0;
        while (o->list[o->lpos] && o->list[o->lpos] != '\n' && n < 259)
            name[n++] = o->list[o->lpos++];
        if (o->list[o->lpos] == '\n')
            o->lpos++;
        BOOL dir = n && name[n - 1] == '/';
        if (dir)
            n--;
        name[n] = 0;
        if (!wild(o->pattern, name) && !(o->pattern[0] == '*' && o->pattern[1] == '.' && o->pattern[2] == '*' &&
                                        !o->pattern[3]))
            continue;
        w_memset(fd, 0, sizeof *fd);
        fd->dwFileAttributes = dir ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_ARCHIVE;
        if (!dir) {
            char p[600];
            w_snprintf(p, sizeof p, o->dir[0] ? "%s/%s" : "%s%s", o->dir, name);
            sl_t size = SYS1(SYS_FILE_SIZE, p);
            fd->nFileSizeLow = size > 0 ? (DWORD)size : 0;
        }
        GetSystemTimeAsFileTime(&fd->ftLastWriteTime);
        fd->ftCreationTime = fd->ftLastAccessTime = fd->ftLastWriteTime;
        w_strncpy0(fd->cFileName, name, MAX_PATH);
        return TRUE;
    }
    last_error = ERROR_NO_MORE_FILES;
    return FALSE;
}

EXPORT HANDLE WINAPI FindFirstFileA(LPCSTR pattern, LPWIN32_FIND_DATAA fd)
{
    char p[260];
    w_path(pattern, p, sizeof p);
    hobj_t *o;
    HANDLE h = hnew(H_FIND, &o);
    if (!h)
        return INVALID_HANDLE_VALUE;
    char *slash = NULL;
    for (char *s = p; *s; s++)
        if (*s == '/')
            slash = s;
    if (slash) {
        *slash = 0;
        w_strncpy0(o->dir, p, sizeof o->dir);
        w_strncpy0(o->pattern, slash + 1, sizeof o->pattern);
    } else {
        o->dir[0] = 0;
        w_strncpy0(o->pattern, p, sizeof o->pattern);
    }
    BOOL has_wild = FALSE;
    for (char *s = o->pattern; *s; s++)
        has_wild |= *s == '*' || *s == '?';
    o->list = heap_alloc(16384, FALSE);
    if (!o->list || SYS3(SYS_LIST_DIR, o->dir, o->list, 16383) < 0) {
        CloseHandle(h);
        last_error = ERROR_PATH_NOT_FOUND;
        return INVALID_HANDLE_VALUE;
    }
    o->list[16383] = 0;
    if (!has_wild && !o->pattern[0]) {
        CloseHandle(h);
        last_error = ERROR_FILE_NOT_FOUND;
        return INVALID_HANDLE_VALUE;
    }
    if (!find_next(o, fd)) {
        CloseHandle(h);
        last_error = ERROR_FILE_NOT_FOUND;
        return INVALID_HANDLE_VALUE;
    }
    return h;
}

EXPORT BOOL WINAPI FindNextFileA(HANDLE h, LPWIN32_FIND_DATAA fd)
{
    hobj_t *o = hget(h, H_FIND);
    return o ? find_next(o, fd) : FALSE;
}

static void find_to_w(const WIN32_FIND_DATAA *a, LPWIN32_FIND_DATAW w)
{
    w_memset(w, 0, sizeof *w);
    w->dwFileAttributes = a->dwFileAttributes;
    w->ftCreationTime = a->ftCreationTime;
    w->ftLastAccessTime = a->ftLastAccessTime;
    w->ftLastWriteTime = a->ftLastWriteTime;
    w->nFileSizeLow = a->nFileSizeLow;
    w_from_utf8(a->cFileName, -1, w->cFileName, MAX_PATH);
}

EXPORT HANDLE WINAPI FindFirstFileW(LPCWSTR pattern, LPWIN32_FIND_DATAW fd)
{
    char p[260];
    WIN32_FIND_DATAA a;
    w_to_utf8(pattern, -1, p, sizeof p);
    HANDLE h = FindFirstFileA(p, &a);
    if (h != INVALID_HANDLE_VALUE)
        find_to_w(&a, fd);
    return h;
}

EXPORT HANDLE WINAPI FindFirstFileExW(LPCWSTR pattern, int level, LPVOID fd, int op, LPVOID filter, DWORD flags)
{
    return FindFirstFileW(pattern, fd);
}

EXPORT BOOL WINAPI FindNextFileW(HANDLE h, LPWIN32_FIND_DATAW fd)
{
    WIN32_FIND_DATAA a;
    if (!FindNextFileA(h, &a))
        return FALSE;
    find_to_w(&a, fd);
    return TRUE;
}

EXPORT BOOL WINAPI FindClose(HANDLE h) { return CloseHandle(h); }

/* ---- other programs --------------------------------------------------------------------- */

static BOOL run_cmd(const char *app, const char *cmd, LPPROCESS_INFORMATION pi)
{
    char prog[260] = "", args[260] = "";
    const char *s = cmd ? cmd : app;
    if (!s)
        return FALSE;
    while (*s == ' ')
        s++;
    int n = 0;
    if (*s == '"') {
        s++;
        while (*s && *s != '"' && n < 259)
            prog[n++] = *s++;
        if (*s == '"')
            s++;
    } else {
        while (*s && *s != ' ' && n < 259)
            prog[n++] = *s++;
    }
    prog[n] = 0;
    while (*s == ' ')
        s++;
    w_strncpy0(args, s, sizeof args);
    if (app)
        w_strncpy0(prog, app, sizeof prog);
    char p[260];
    w_path(prog, p, sizeof p);
    if (SYS2(SYS_RUN, p, args[0] ? args : NULL) != 0 && SYS2(SYS_RUN, prog, args[0] ? args : NULL) != 0) {
        last_error = ERROR_FILE_NOT_FOUND;
        return FALSE;
    }
    if (pi) {
        hobj_t *o;
        w_memset(pi, 0, sizeof *pi);
        pi->hProcess = hnew(H_PROCESS, &o);
        pi->hThread = (HANDLE)-2;
        pi->dwProcessId = 1000;
        pi->dwThreadId = 1001;
    }
    return TRUE;
}

EXPORT BOOL WINAPI CreateProcessA(LPCSTR app, LPSTR cmd, LPSECURITY_ATTRIBUTES pa, LPSECURITY_ATTRIBUTES ta, BOOL inh,
                                  DWORD flags, LPVOID env, LPCSTR dir, LPSTARTUPINFOA si, LPPROCESS_INFORMATION pi)
{
    return run_cmd(app, cmd, pi);
}

EXPORT BOOL WINAPI CreateProcessW(LPCWSTR app, LPWSTR cmd, LPSECURITY_ATTRIBUTES pa, LPSECURITY_ATTRIBUTES ta, BOOL inh,
                                  DWORD flags, LPVOID env, LPCWSTR dir, LPSTARTUPINFOW si, LPPROCESS_INFORMATION pi)
{
    char a[260], c[520];
    if (app)
        w_to_utf8(app, -1, a, sizeof a);
    if (cmd)
        w_to_utf8(cmd, -1, c, sizeof c);
    return run_cmd(app ? a : NULL, cmd ? c : NULL, pi);
}

EXPORT UINT WINAPI WinExec(LPCSTR cmd, UINT show) { return run_cmd(NULL, cmd, NULL) ? 32 : 2; }
EXPORT BOOL WINAPI GetExitCodeProcess(HANDLE h, LPDWORD code) { if (code) *code = 0; return TRUE; }
EXPORT BOOL WINAPI GetExitCodeThread(HANDLE h, LPDWORD code) { if (code) *code = 0; return TRUE; }

/* ---- text ------------------------------------------------------------------------------- */

EXPORT UINT WINAPI GetACP(void) { return 1252; }
EXPORT UINT WINAPI GetOEMCP(void) { return 437; }
EXPORT BOOL WINAPI IsValidCodePage(UINT cp) { return cp == 1252 || cp == 437 || cp == CP_UTF8 || cp == 0 || cp == 1; }
typedef struct { UINT MaxCharSize; BYTE DefaultChar[2]; BYTE LeadByte[12]; } CPINFO;
EXPORT BOOL WINAPI GetCPInfo(UINT cp, CPINFO *ci)
{
    w_memset(ci, 0, sizeof *ci);
    ci->MaxCharSize = cp == CP_UTF8 ? 4 : 1;
    ci->DefaultChar[0] = '?';
    return TRUE;
}

EXPORT int WINAPI MultiByteToWideChar(UINT cp, DWORD flags, LPCSTR s, int n, LPWSTR out, int outn)
{
    if (n < 0)
        n = w_strlen(s) + 1;
    if (cp == CP_UTF8) {
        int need = w_from_utf8(s, n, NULL, 0);
        if (!outn)
            return need;
        if (need > outn) {
            last_error = ERROR_INSUFFICIENT_BUFFER;
            return 0;
        }
        WCHAR tmp[1];
        (void)tmp;
        /* w_from_utf8 always ends the output with 0; give it room, then count */
        int got = 0;
        for (int i = 0; i < n;) {
            int len = 1;
            unsigned char c = (unsigned char)s[i];
            if (c >= 0xF0) len = 4; else if (c >= 0xE0) len = 3; else if (c >= 0xC0) len = 2;
            if (i + len > n) len = n - i;
            WCHAR w[3];
            int k = w_from_utf8(s + i, len, w, 3);
            if (k == 0 && s[i] == 0) w[0] = 0, k = 1;
            for (int j = 0; j < k && got < outn; j++)
                out[got++] = w[j];
            i += len;
        }
        return got;
    }
    if (!outn)
        return n;
    if (n > outn) {
        last_error = ERROR_INSUFFICIENT_BUFFER;
        return 0;
    }
    for (int i = 0; i < n; i++)
        out[i] = (unsigned char)s[i];
    return n;
}

EXPORT int WINAPI WideCharToMultiByte(UINT cp, DWORD flags, LPCWSTR s, int n, LPSTR out, int outn, LPCSTR def,
                                      LPBOOL used)
{
    if (n < 0)
        n = w_wcslen(s) + 1;
    if (used)
        *used = FALSE;
    if (cp == CP_UTF8) {
        int got = 0;
        for (int i = 0; i < n; i++) {
            char b[5];
            int k;
            if (!s[i]) {
                b[0] = 0;
                k = 1;
            } else {
                int pair = s[i] >= 0xD800 && s[i] < 0xDC00 && i + 1 < n;
                k = w_to_utf8(s + i, pair ? 2 : 1, b, sizeof b);
                i += pair;
            }
            if (outn) {
                if (got + k > outn) {
                    last_error = ERROR_INSUFFICIENT_BUFFER;
                    return 0;
                }
                w_memcpy(out + got, b, k);
            }
            got += k;
        }
        return got;
    }
    if (!outn)
        return n;
    if (n > outn) {
        last_error = ERROR_INSUFFICIENT_BUFFER;
        return 0;
    }
    for (int i = 0; i < n; i++) {
        if (s[i] < 256) {
            out[i] = (char)s[i];
        } else {
            out[i] = def ? *def : '?';
            if (used)
                *used = TRUE;
        }
    }
    return n;
}

EXPORT int WINAPI lstrlenA(LPCSTR s) { return w_strlen(s); }
EXPORT int WINAPI lstrlenW(LPCWSTR s) { return w_wcslen(s); }
EXPORT LPSTR WINAPI lstrcpyA(LPSTR d, LPCSTR s) { char *r = d; while ((*d++ = *s++)); return r; }
EXPORT LPWSTR WINAPI lstrcpyW(LPWSTR d, LPCWSTR s) { WCHAR *r = d; while ((*d++ = *s++)); return r; }
EXPORT LPSTR WINAPI lstrcpynA(LPSTR d, LPCSTR s, int n) { return w_strncpy0(d, s, n); }
EXPORT LPWSTR WINAPI lstrcpynW(LPWSTR d, LPCWSTR s, int n)
{
    int i = 0;
    for (; i < n - 1 && s[i]; i++)
        d[i] = s[i];
    if (n > 0)
        d[i] = 0;
    return d;
}
EXPORT LPSTR WINAPI lstrcatA(LPSTR d, LPCSTR s) { lstrcpyA(d + w_strlen(d), s); return d; }
EXPORT LPWSTR WINAPI lstrcatW(LPWSTR d, LPCWSTR s) { lstrcpyW(d + w_wcslen(d), s); return d; }
EXPORT int WINAPI lstrcmpA(LPCSTR a, LPCSTR b)
{
    while (*a && *a == *b)
        a++, b++;
    int c = (unsigned char)*a - (unsigned char)*b;
    return c < 0 ? -1 : c > 0;
}
EXPORT int WINAPI lstrcmpiA(LPCSTR a, LPCSTR b)
{
    int c = w_stricmp(a, b);
    return c < 0 ? -1 : c > 0;
}
EXPORT int WINAPI lstrcmpW(LPCWSTR a, LPCWSTR b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a < *b ? -1 : *a > *b;
}
EXPORT int WINAPI lstrcmpiW(LPCWSTR a, LPCWSTR b)
{
    while (*a && w_tolower(*a) == w_tolower(*b))
        a++, b++;
    int x = w_tolower(*a), y = w_tolower(*b);
    return x < y ? -1 : x > y;
}

EXPORT int WINAPI CompareStringA(DWORD lcid, DWORD flags, LPCSTR a, int na, LPCSTR b, int nb)
{
    if (na < 0) na = w_strlen(a);
    if (nb < 0) nb = w_strlen(b);
    for (int i = 0; i < na && i < nb; i++) {
        int x = (unsigned char)a[i], y = (unsigned char)b[i];
        if (flags & 1)
            x = w_tolower(x), y = w_tolower(y);
        if (x != y)
            return x < y ? 1 : 3;
    }
    return na < nb ? 1 : na > nb ? 3 : 2;
}
EXPORT int WINAPI CompareStringW(DWORD lcid, DWORD flags, LPCWSTR a, int na, LPCWSTR b, int nb)
{
    if (na < 0) na = w_wcslen(a);
    if (nb < 0) nb = w_wcslen(b);
    for (int i = 0; i < na && i < nb; i++) {
        int x = a[i], y = b[i];
        if (flags & 1)
            x = w_tolower(x), y = w_tolower(y);
        if (x != y)
            return x < y ? 1 : 3;
    }
    return na < nb ? 1 : na > nb ? 3 : 2;
}
EXPORT int WINAPI CompareStringEx(LPCWSTR loc, DWORD flags, LPCWSTR a, int na, LPCWSTR b, int nb, void *v, void *r, LPARAM p)
{
    return CompareStringW(0, flags, a, na, b, nb);
}
EXPORT int WINAPI CompareStringOrdinal(LPCWSTR a, int na, LPCWSTR b, int nb, BOOL ignore_case)
{
    return CompareStringW(0, ignore_case ? 1 : 0, a, na, b, nb);
}

EXPORT BOOL WINAPI GetStringTypeW(DWORD type, LPCWSTR s, int n, LPWORD out)
{
    if (n < 0)
        n = w_wcslen(s) + 1;
    for (int i = 0; i < n; i++) {
        WCHAR c = s[i];
        WORD t = 0;
        if (c >= 'A' && c <= 'Z') t |= 0x1 | 0x100;
        if (c >= 'a' && c <= 'z') t |= 0x2 | 0x100;
        if (c >= '0' && c <= '9') t |= 0x4;
        if (c == ' ' || (c >= 9 && c <= 13)) t |= 0x8;
        if (c == ' ' || c == '\t') t |= 0x40;
        if (c < 32 || c == 127) t |= 0x20;
        if ((c >= '!' && c <= '/') || (c >= ':' && c <= '@') || (c >= '[' && c <= '`') || (c >= '{' && c <= '~')) t |= 0x10;
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')) t |= 0x80;
        out[i] = type == 1 ? t : 0;
    }
    return TRUE;
}
EXPORT BOOL WINAPI GetStringTypeExW(DWORD lcid, DWORD type, LPCWSTR s, int n, LPWORD out) { return GetStringTypeW(type, s, n, out); }

EXPORT int WINAPI LCMapStringW(DWORD lcid, DWORD flags, LPCWSTR s, int n, LPWSTR out, int outn)
{
    if (n < 0)
        n = w_wcslen(s) + 1;
    if (!outn)
        return n;
    for (int i = 0; i < n && i < outn; i++)
        out[i] = (WCHAR)((flags & 0x100) ? w_tolower(s[i]) : (flags & 0x200) ? w_toupper(s[i]) : s[i]);
    return n < outn ? n : outn;
}
EXPORT int WINAPI LCMapStringEx(LPCWSTR loc, DWORD flags, LPCWSTR s, int n, LPWSTR out, int outn, void *a, void *b, LPARAM c)
{
    return LCMapStringW(0, flags, s, n, out, outn);
}

EXPORT DWORD WINAPI GetUserDefaultLCID(void) { return 0x409; }
EXPORT DWORD WINAPI GetSystemDefaultLCID(void) { return 0x409; }
EXPORT WORD WINAPI GetUserDefaultLangID(void) { return 0x409; }
EXPORT WORD WINAPI GetSystemDefaultLangID(void) { return 0x409; }
EXPORT WORD WINAPI GetUserDefaultUILanguage(void) { return 0x409; }
EXPORT DWORD WINAPI GetThreadLocale(void) { return 0x409; }
EXPORT BOOL WINAPI IsValidLocale(DWORD lcid, DWORD flags) { return TRUE; }
EXPORT int WINAPI GetUserDefaultLocaleName(LPWSTR buf, int n) { return w_from_utf8("en-US", -1, buf, n) + 1; }
EXPORT int WINAPI GetLocaleInfoA(DWORD lcid, DWORD type, LPSTR buf, int n)
{
    const char *v;
    switch (type & 0xFFFF) {
    case 0x0E: v = "."; break;              /* LOCALE_SDECIMAL */
    case 0x0F: v = ","; break;              /* LOCALE_STHOUSAND */
    case 0x1D: v = "/"; break;
    case 0x1E: v = ":"; break;
    case 0x59: v = "en"; break;
    case 0x5A: v = "US"; break;
    case 0x1004: v = "1252"; break;
    default: v = ""; break;
    }
    int len = w_strlen(v) + 1;
    if (!n)
        return len;
    w_strncpy0(buf, v, n);
    return len <= n ? len : 0;
}
EXPORT int WINAPI GetLocaleInfoW(DWORD lcid, DWORD type, LPWSTR buf, int n)
{
    char a[16];
    int len = GetLocaleInfoA(lcid, type, a, sizeof a);
    if (!n)
        return len;
    w_from_utf8(a, -1, buf, n);
    return len <= n ? len : 0;
}
EXPORT int WINAPI GetLocaleInfoEx(LPCWSTR name, DWORD type, LPWSTR buf, int n) { return GetLocaleInfoW(0x409, type, buf, n); }

/* ---- the system ---------------------------------------------------------------------------- */

EXPORT DWORD WINAPI GetVersion(void) { return 0x4A65000A; }      /* 10.0, build 19045: Windows 10 */
EXPORT BOOL WINAPI GetVersionExA(LPOSVERSIONINFOA v)
{
    v->dwMajorVersion = 10;
    v->dwMinorVersion = 0;
    v->dwBuildNumber = 19045;
    v->dwPlatformId = 2;
    w_strncpy0(v->szCSDVersion, "RibOS 10", 128);
    return TRUE;
}
EXPORT BOOL WINAPI GetVersionExW(LPOSVERSIONINFOW v)
{
    v->dwMajorVersion = 10;
    v->dwMinorVersion = 0;
    v->dwBuildNumber = 19045;
    v->dwPlatformId = 2;
    w_from_utf8("RibOS 10", -1, v->szCSDVersion, 128);
    return TRUE;
}
EXPORT void WINAPI GetSystemInfo(LPSYSTEM_INFO si)
{
    w_memset(si, 0, sizeof *si);
    /* as on Windows on ARM: an x64 program (run by ribx64.dll) is told it is on an x64 PC */
    si->wProcessorArchitecture = start && start->x64_end ? PROCESSOR_ARCHITECTURE_AMD64 : PROCESSOR_ARCHITECTURE_ARM64;
    si->dwPageSize = 4096;
    si->lpMinimumApplicationAddress = (LPVOID)RIBOS_USER_BASE;
    si->lpMaximumApplicationAddress = (LPVOID)(RIBOS_USER_BASE + (1ULL << 30));
    si->dwActiveProcessorMask = 1;
    si->dwNumberOfProcessors = 1;
    si->dwAllocationGranularity = 65536;
    si->wProcessorLevel = 8;
}
EXPORT void WINAPI GetNativeSystemInfo(LPSYSTEM_INFO si)
{
    GetSystemInfo(si);
    si->wProcessorArchitecture = PROCESSOR_ARCHITECTURE_ARM64;
}
EXPORT BOOL WINAPI IsWow64Process(HANDLE h, PBOOL r) { *r = FALSE; return TRUE; }
EXPORT BOOL WINAPI GetComputerNameA(LPSTR buf, LPDWORD n)
{
    w_strncpy0(buf, "RIBOS-PC", *n);
    *n = 8;
    return TRUE;
}
EXPORT BOOL WINAPI GetComputerNameW(LPWSTR buf, LPDWORD n)
{
    w_from_utf8("RIBOS-PC", -1, buf, *n);
    *n = 8;
    return TRUE;
}
EXPORT BOOL WINAPI Beep(DWORD f, DWORD ms) { return TRUE; }

EXPORT DWORD WINAPI FormatMessageA(DWORD flags, LPCVOID src, DWORD id, DWORD lang, LPSTR buf, DWORD n, va_list *args)
{
    char msg[256];
    if ((flags & FORMAT_MESSAGE_FROM_SYSTEM)) {
        const char *t;
        switch (id) {
        case 0: t = "The operation completed successfully."; break;
        case 2: t = "The system cannot find the file specified."; break;
        case 3: t = "The system cannot find the path specified."; break;
        case 5: t = "Access is denied."; break;
        case 8: t = "Not enough memory is available to process this command."; break;
        case 50: t = "The request is not supported."; break;
        default: t = NULL; break;
        }
        if (t)
            w_snprintf(msg, sizeof msg, "%s\r\n", t);
        else
            w_snprintf(msg, sizeof msg, "Error %lu.\r\n", (unsigned long)id);
    } else if (src) {
        w_strncpy0(msg, src, sizeof msg);
    } else {
        return 0;
    }
    DWORD len = w_strlen(msg);
    if (flags & FORMAT_MESSAGE_ALLOCATE_BUFFER) {
        char *p = heap_alloc(len + 1 > n ? len + 1 : n, FALSE);
        if (!p)
            return 0;
        w_strncpy0(p, msg, len + 1);
        *(char **)buf = p;
        return len;
    }
    if (n <= len) {
        last_error = ERROR_INSUFFICIENT_BUFFER;
        return 0;
    }
    w_strncpy0(buf, msg, n);
    return len;
}

EXPORT DWORD WINAPI FormatMessageW(DWORD flags, LPCVOID src, DWORD id, DWORD lang, LPWSTR buf, DWORD n, va_list *args)
{
    char tmp[256];
    char src8[256];
    if (src && !(flags & FORMAT_MESSAGE_FROM_SYSTEM))
        w_to_utf8(src, -1, src8, sizeof src8);
    DWORD len = FormatMessageA(flags & ~FORMAT_MESSAGE_ALLOCATE_BUFFER, src ? src8 : NULL, id, lang, tmp, sizeof tmp, args);
    if (!len)
        return 0;
    if (flags & FORMAT_MESSAGE_ALLOCATE_BUFFER) {
        WCHAR *p = heap_alloc((len + 1) * 2, FALSE);
        if (!p)
            return 0;
        w_from_utf8(tmp, -1, p, len + 1);
        *(WCHAR **)buf = p;
        return len;
    }
    return w_from_utf8(tmp, -1, buf, n);
}

EXPORT int WINAPI MulDiv(int a, int b, int c)
{
    if (!c)
        return -1;
    int64_t v = (int64_t)a * b;
    return (int)((v + (((v < 0) != (c < 0)) ? -c / 2 : c / 2)) / c);
}

EXPORT BOOL WINAPI QueryPerformanceCounterEx(void) { return FALSE; }
