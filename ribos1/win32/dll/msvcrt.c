/* RibOS - msvcrt.dll: the C library for Windows programs. RibOS also loads
 * it for the newer names of Microsoft's C runtime (ucrtbase.dll, the
 * api-ms-win-crt-*.dll set and vcruntime140.dll), so it has both the old
 * entry points (__getmainargs, __iob_func ...) and the new ones
 * (_initialize_narrow_environment, __stdio_common_vfprintf ...). Files go
 * through kernel32.dll. */
#include "w32.h"

#define CRT __declspec(dllexport)
typedef unsigned short wint_t;
static void flush_all(void);
static void box(const char *text, const char *title) { flush_all(); SYS3(SYS_MSGBOX, title, text, RIBOS_MB_ICONERROR); }
typedef struct { int quot, rem; } div_t;
typedef struct { long quot, rem; } ldiv_t;
typedef long long time64_t;
struct tm { int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst; };

/* ---- memory and strings ---------------------------------------------------------- */

CRT void *memcpy(void *d, const void *s, size_t n)
{
    char *a = d;
    const char *b = s;
    if (!(((uintptr_t)a | (uintptr_t)b | n) & 7)) {
        uint64_t *x = d;
        const uint64_t *y = s;
        for (size_t i = 0; i < n / 8; i++)
            x[i] = y[i];
        return d;
    }
    while (n--)
        *a++ = *b++;
    return d;
}
CRT void *memmove(void *d, const void *s, size_t n)
{
    char *a = d;
    const char *b = s;
    if (a < b)
        while (n--)
            *a++ = *b++;
    else
        while (n--)
            a[n] = b[n];
    return d;
}
CRT void *memset(void *d, int c, size_t n)
{
    char *a = d;
    while (n--)
        *a++ = (char)c;
    return d;
}
CRT int memcmp(const void *x, const void *y, size_t n)
{
    const unsigned char *a = x, *b = y;
    for (; n; n--, a++, b++)
        if (*a != *b)
            return *a - *b;
    return 0;
}
CRT void *memchr(const void *s, int c, size_t n)
{
    const unsigned char *p = s;
    for (; n; n--, p++)
        if (*p == (unsigned char)c)
            return (void *)p;
    return NULL;
}
CRT int memcpy_s(void *d, size_t dn, const void *s, size_t n) { if (n > dn) return 34; memcpy(d, s, n); return 0; }
CRT int memmove_s(void *d, size_t dn, const void *s, size_t n) { if (n > dn) return 34; memmove(d, s, n); return 0; }
CRT size_t strlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
CRT size_t strnlen(const char *s, size_t m) { size_t n = 0; while (n < m && s[n]) n++; return n; }
CRT char *strcpy(char *d, const char *s) { char *r = d; while ((*d++ = *s++)); return r; }
CRT char *strncpy(char *d, const char *s, size_t n)
{
    size_t i = 0;
    for (; i < n && s[i]; i++)
        d[i] = s[i];
    for (; i < n; i++)
        d[i] = 0;
    return d;
}
CRT char *strcat(char *d, const char *s) { strcpy(d + strlen(d), s); return d; }
CRT char *strncat(char *d, const char *s, size_t n)
{
    char *e = d + strlen(d);
    while (n-- && *s)
        *e++ = *s++;
    *e = 0;
    return d;
}
CRT int strcpy_s(char *d, size_t n, const char *s) { if (!d || strlen(s) >= n) { if (d && n) d[0] = 0; return 34; } strcpy(d, s); return 0; }
CRT int strcat_s(char *d, size_t n, const char *s) { if (!d || strlen(d) + strlen(s) >= n) return 34; strcat(d, s); return 0; }
CRT int strncpy_s(char *d, size_t n, const char *s, size_t c)
{
    size_t k = strnlen(s, c);
    if (!d || k >= n) { if (d && n) d[0] = 0; return 34; }
    memcpy(d, s, k);
    d[k] = 0;
    return 0;
}
CRT int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return (unsigned char)*a - (unsigned char)*b;
}
CRT int strncmp(const char *a, const char *b, size_t n)
{
    for (; n; n--, a++, b++)
        if (*a != *b || !*a)
            return (unsigned char)*a - (unsigned char)*b;
    return 0;
}
CRT int tolower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
CRT int toupper(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
CRT int _tolower(int c) { return c + 32; }
CRT int _toupper(int c) { return c - 32; }
CRT int _stricmp(const char *a, const char *b)
{
    while (*a && tolower((unsigned char)*a) == tolower((unsigned char)*b))
        a++, b++;
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}
CRT int _strnicmp(const char *a, const char *b, size_t n)
{
    for (; n; n--, a++, b++) {
        int x = tolower((unsigned char)*a), y = tolower((unsigned char)*b);
        if (x != y || !x)
            return x - y;
    }
    return 0;
}
CRT int _strcmpi(const char *a, const char *b) { return _stricmp(a, b); }
CRT int stricmp(const char *a, const char *b) { return _stricmp(a, b); }
CRT int strnicmp(const char *a, const char *b, size_t n) { return _strnicmp(a, b, n); }
CRT int strcoll(const char *a, const char *b) { return strcmp(a, b); }
CRT int _stricoll(const char *a, const char *b) { return _stricmp(a, b); }
CRT size_t strxfrm(char *d, const char *s, size_t n) { size_t k = strlen(s); if (n) strncpy(d, s, n); return k; }
CRT char *strchr(const char *s, int c)
{
    for (;; s++) {
        if (*s == (char)c)
            return (char *)s;
        if (!*s)
            return NULL;
    }
}
CRT char *strrchr(const char *s, int c)
{
    const char *r = NULL;
    for (;; s++) {
        if (*s == (char)c)
            r = s;
        if (!*s)
            return (char *)r;
    }
}
CRT char *strstr(const char *h, const char *n)
{
    size_t k = strlen(n);
    if (!k)
        return (char *)h;
    for (; *h; h++)
        if (*h == *n && !strncmp(h, n, k))
            return (char *)h;
    return NULL;
}
CRT size_t strspn(const char *s, const char *a)
{
    size_t n = 0;
    while (s[n] && strchr(a, s[n]))
        n++;
    return n;
}
CRT size_t strcspn(const char *s, const char *a)
{
    size_t n = 0;
    while (s[n] && !strchr(a, s[n]))
        n++;
    return n;
}
CRT char *strpbrk(const char *s, const char *a)
{
    for (; *s; s++)
        if (strchr(a, *s))
            return (char *)s;
    return NULL;
}
static char *tok_save;
CRT char *strtok_s(char *s, const char *d, char **save)
{
    if (!s)
        s = *save;
    if (!s)
        return NULL;
    s += strspn(s, d);
    if (!*s) {
        *save = NULL;
        return NULL;
    }
    char *e = s + strcspn(s, d);
    if (*e)
        *e++ = 0;
    else
        e = NULL;
    *save = e;
    return s;
}
CRT char *strtok(char *s, const char *d) { return strtok_s(s, d, &tok_save); }
CRT char *_strrev(char *s)
{
    size_t n = strlen(s);
    for (size_t i = 0; i < n / 2; i++) {
        char t = s[i];
        s[i] = s[n - 1 - i];
        s[n - 1 - i] = t;
    }
    return s;
}
CRT char *_strupr(char *s) { for (char *p = s; *p; p++) *p = (char)toupper((unsigned char)*p); return s; }
CRT char *_strlwr(char *s) { for (char *p = s; *p; p++) *p = (char)tolower((unsigned char)*p); return s; }
CRT int _strupr_s(char *s, size_t n) { _strupr(s); return 0; }
CRT int _strlwr_s(char *s, size_t n) { _strlwr(s); return 0; }

CRT size_t wcslen(const wchar_t *s) { size_t n = 0; while (s[n]) n++; return n; }
CRT size_t wcsnlen(const wchar_t *s, size_t m) { size_t n = 0; while (n < m && s[n]) n++; return n; }
CRT wchar_t *wcscpy(wchar_t *d, const wchar_t *s) { wchar_t *r = d; while ((*d++ = *s++)); return r; }
CRT wchar_t *wcsncpy(wchar_t *d, const wchar_t *s, size_t n)
{
    size_t i = 0;
    for (; i < n && s[i]; i++)
        d[i] = s[i];
    for (; i < n; i++)
        d[i] = 0;
    return d;
}
CRT wchar_t *wcscat(wchar_t *d, const wchar_t *s) { wcscpy(d + wcslen(d), s); return d; }
CRT wchar_t *wcsncat(wchar_t *d, const wchar_t *s, size_t n)
{
    wchar_t *e = d + wcslen(d);
    while (n-- && *s)
        *e++ = *s++;
    *e = 0;
    return d;
}
CRT int wcscpy_s(wchar_t *d, size_t n, const wchar_t *s) { if (!d || wcslen(s) >= n) { if (d && n) d[0] = 0; return 34; } wcscpy(d, s); return 0; }
CRT int wcscat_s(wchar_t *d, size_t n, const wchar_t *s) { if (!d || wcslen(d) + wcslen(s) >= n) return 34; wcscat(d, s); return 0; }
CRT int wcsncpy_s(wchar_t *d, size_t n, const wchar_t *s, size_t c)
{
    size_t k = wcsnlen(s, c);
    if (!d || k >= n) { if (d && n) d[0] = 0; return 34; }
    memcpy(d, s, k * 2);
    d[k] = 0;
    return 0;
}
CRT int wcscmp(const wchar_t *a, const wchar_t *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a - *b;
}
CRT int wcsncmp(const wchar_t *a, const wchar_t *b, size_t n)
{
    for (; n; n--, a++, b++)
        if (*a != *b || !*a)
            return *a - *b;
    return 0;
}
CRT wint_t towlower(wint_t c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
CRT wint_t towupper(wint_t c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
CRT int _wcsicmp(const wchar_t *a, const wchar_t *b)
{
    while (*a && towlower(*a) == towlower(*b))
        a++, b++;
    return towlower(*a) - towlower(*b);
}
CRT int _wcsnicmp(const wchar_t *a, const wchar_t *b, size_t n)
{
    for (; n; n--, a++, b++) {
        int x = towlower(*a), y = towlower(*b);
        if (x != y || !x)
            return x - y;
    }
    return 0;
}
CRT int wcscoll(const wchar_t *a, const wchar_t *b) { return wcscmp(a, b); }
CRT wchar_t *wcschr(const wchar_t *s, wchar_t c)
{
    for (;; s++) {
        if (*s == c)
            return (wchar_t *)s;
        if (!*s)
            return NULL;
    }
}
CRT wchar_t *wcsrchr(const wchar_t *s, wchar_t c)
{
    const wchar_t *r = NULL;
    for (;; s++) {
        if (*s == c)
            r = s;
        if (!*s)
            return (wchar_t *)r;
    }
}
CRT wchar_t *wcsstr(const wchar_t *h, const wchar_t *n)
{
    size_t k = wcslen(n);
    if (!k)
        return (wchar_t *)h;
    for (; *h; h++)
        if (!wcsncmp(h, n, k))
            return (wchar_t *)h;
    return NULL;
}
CRT size_t wcsspn(const wchar_t *s, const wchar_t *a) { size_t n = 0; while (s[n] && wcschr(a, s[n])) n++; return n; }
CRT size_t wcscspn(const wchar_t *s, const wchar_t *a) { size_t n = 0; while (s[n] && !wcschr(a, s[n])) n++; return n; }
CRT wchar_t *wcspbrk(const wchar_t *s, const wchar_t *a) { for (; *s; s++) if (wcschr(a, *s)) return (wchar_t *)s; return NULL; }
CRT wchar_t *wcstok_s(wchar_t *s, const wchar_t *d, wchar_t **save)
{
    if (!s)
        s = *save;
    if (!s)
        return NULL;
    s += wcsspn(s, d);
    if (!*s) {
        *save = NULL;
        return NULL;
    }
    wchar_t *e = s + wcscspn(s, d);
    if (*e)
        *e++ = 0;
    else
        e = NULL;
    *save = e;
    return s;
}
CRT wchar_t *wcstok(wchar_t *s, const wchar_t *d, wchar_t **save) { return wcstok_s(s, d, save); }
CRT wchar_t *wmemcpy(wchar_t *d, const wchar_t *s, size_t n) { return memcpy(d, s, n * 2); }
CRT wchar_t *wmemmove(wchar_t *d, const wchar_t *s, size_t n) { return memmove(d, s, n * 2); }
CRT wchar_t *wmemset(wchar_t *d, wchar_t c, size_t n) { for (size_t i = 0; i < n; i++) d[i] = c; return d; }
CRT int wmemcmp(const wchar_t *a, const wchar_t *b, size_t n) { for (size_t i = 0; i < n; i++) if (a[i] != b[i]) return a[i] - b[i]; return 0; }
CRT wchar_t *wmemchr(const wchar_t *s, wchar_t c, size_t n) { for (size_t i = 0; i < n; i++) if (s[i] == c) return (wchar_t *)s + i; return NULL; }
CRT wchar_t *_wcslwr(wchar_t *s) { for (wchar_t *p = s; *p; p++) *p = towlower(*p); return s; }
CRT wchar_t *_wcsupr(wchar_t *s) { for (wchar_t *p = s; *p; p++) *p = towupper(*p); return s; }

/* ---- ctype --------------------------------------------------------------------------- */

CRT int isdigit(int c) { return c >= '0' && c <= '9'; }
CRT int isalpha(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
CRT int isalnum(int c) { return isalpha(c) || isdigit(c); }
CRT int isspace(int c) { return c == ' ' || (c >= 9 && c <= 13); }
CRT int isupper(int c) { return c >= 'A' && c <= 'Z'; }
CRT int islower(int c) { return c >= 'a' && c <= 'z'; }
CRT int isxdigit(int c) { return isdigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
CRT int isprint(int c) { return c >= 32 && c < 127; }
CRT int isgraph(int c) { return c > 32 && c < 127; }
CRT int iscntrl(int c) { return (c >= 0 && c < 32) || c == 127; }
CRT int ispunct(int c) { return isgraph(c) && !isalnum(c); }
CRT int isblank(int c) { return c == ' ' || c == '\t'; }
CRT int isascii(int c) { return c >= 0 && c < 128; }
CRT int __isascii(int c) { return isascii(c); }
CRT int iswalpha(wint_t c) { return isalpha(c) || c >= 0xC0; }
CRT int iswdigit(wint_t c) { return isdigit(c); }
CRT int iswspace(wint_t c) { return isspace(c); }
CRT int iswalnum(wint_t c) { return iswalpha(c) || isdigit(c); }
CRT int iswupper(wint_t c) { return isupper(c); }
CRT int iswlower(wint_t c) { return islower(c); }
CRT int iswxdigit(wint_t c) { return isxdigit(c); }
CRT int iswprint(wint_t c) { return c >= 32 && c != 127; }
CRT int iswpunct(wint_t c) { return c < 128 && ispunct(c); }
CRT int iswcntrl(wint_t c) { return iscntrl(c); }
CRT int iswctype(wint_t c, unsigned short t)
{
    return ((t & 1) && isupper(c)) || ((t & 2) && islower(c)) || ((t & 4) && isdigit(c)) || ((t & 8) && isspace(c)) ||
           ((t & 0x10) && iswpunct(c)) || ((t & 0x20) && iscntrl(c)) || ((t & 0x80) && isxdigit(c)) ||
           ((t & 0x100) && iswalpha(c));
}
static unsigned short ctype_table[257];
static void ctype_init(void)
{
    if (ctype_table[1 + 'A'])
        return;
    for (int c = 0; c < 256; c++) {
        unsigned short t = 0;
        if (c < 128) {
            if (isupper(c)) t |= 1;
            if (islower(c)) t |= 2;
            if (isdigit(c)) t |= 4;
            if (isspace(c)) t |= 8;
            if (ispunct(c)) t |= 0x10;
            if (iscntrl(c)) t |= 0x20;
            if (c == ' ') t |= 0x40;
            if (isxdigit(c)) t |= 0x80;
            if (isalpha(c)) t |= 0x100;
        }
        ctype_table[c + 1] = t;
    }
}
CRT const unsigned short *__pctype_func(void) { ctype_init(); return ctype_table + 1; }
CRT const unsigned short **__p__pctype(void) { static const unsigned short *p; ctype_init(); p = ctype_table + 1; return &p; }
CRT int _isctype(int c, int m) { ctype_init(); return c >= -1 && c < 256 ? ctype_table[c + 1] & m : 0; }
CRT int _isctype_l(int c, int m, void *l) { return _isctype(c, m); }
CRT int ___mb_cur_max_func(void) { return 1; }
CRT int __mb_cur_max = 1;
CRT unsigned ___lc_codepage_func(void) { return 1252; }
CRT unsigned ___lc_collate_cp_func(void) { return 1252; }
CRT wchar_t **___lc_locale_name_func(void) { static wchar_t *n[6]; return n; }
CRT char *setlocale(int cat, const char *loc) { return (char *)"C"; }
CRT wchar_t *_wsetlocale(int cat, const wchar_t *loc) { return (wchar_t *)L"C"; }
struct lconv { char *decimal_point, *thousands_sep, *grouping, *int_curr_symbol, *currency_symbol, *mon_decimal_point,
               *mon_thousands_sep, *mon_grouping, *positive_sign, *negative_sign;
               char int_frac_digits, frac_digits, p_cs_precedes, p_sep_by_space, n_cs_precedes, n_sep_by_space, p_sign_posn,
               n_sign_posn; };
CRT struct lconv *localeconv(void)
{
    static struct lconv l = { ".", "", "", "", "", "", "", "", "", "-", 127, 127, 127, 127, 127, 127, 127, 127 };
    return &l;
}
CRT int _configthreadlocale(int f) { return 2; }
CRT void *_create_locale(int c, const char *l) { return (void *)1; }
CRT void _free_locale(void *l) { }
CRT void *_get_current_locale(void) { return (void *)1; }
CRT int mbtowc(wchar_t *w, const char *s, size_t n)
{
    if (!s)
        return 0;
    if (!n)
        return -1;
    if (w)
        *w = (unsigned char)*s;
    return *s ? 1 : 0;
}
CRT int wctomb(char *s, wchar_t w)
{
    if (!s)
        return 0;
    *s = w < 256 ? (char)w : '?';
    return 1;
}
CRT size_t mbstowcs(wchar_t *d, const char *s, size_t n)
{
    size_t i = 0;
    for (; s[i] && (!d || i < n); i++)
        if (d)
            d[i] = (unsigned char)s[i];
    if (d && i < n)
        d[i] = 0;
    return i;
}
CRT size_t wcstombs(char *d, const wchar_t *s, size_t n)
{
    size_t i = 0;
    for (; s[i] && (!d || i < n); i++)
        if (d)
            d[i] = s[i] < 256 ? (char)s[i] : '?';
    if (d && i < n)
        d[i] = 0;
    return i;
}
CRT int mbstowcs_s(size_t *r, wchar_t *d, size_t dn, const char *s, size_t n)
{
    size_t k = mbstowcs(d, s, dn ? dn - 1 : 0);
    if (d && dn)
        d[k < dn ? k : dn - 1] = 0;
    if (r)
        *r = k + 1;
    return 0;
}
CRT int wcstombs_s(size_t *r, char *d, size_t dn, const wchar_t *s, size_t n)
{
    size_t k = wcstombs(d, s, dn ? dn - 1 : 0);
    if (d && dn)
        d[k < dn ? k : dn - 1] = 0;
    if (r)
        *r = k + 1;
    return 0;
}
CRT int mblen(const char *s, size_t n) { return s && *s ? 1 : 0; }
CRT wint_t btowc(int c) { return c == -1 ? 0xFFFF : (unsigned char)c; }
CRT int wctob(wint_t c) { return c < 256 ? (int)c : -1; }
CRT size_t mbrtowc(wchar_t *w, const char *s, size_t n, void *st) { return s ? (size_t)mbtowc(w, s, n) : 0; }
CRT size_t wcrtomb(char *s, wchar_t w, void *st) { return s ? (size_t)wctomb(s, w) : 1; }
CRT size_t mbrlen(const char *s, size_t n, void *st) { return s && *s ? 1 : 0; }

/* ---- errno ------------------------------------------------------------------------------ */

static int err_no, dos_err_no;
CRT int *_errno(void) { return &err_no; }
CRT unsigned long *__doserrno(void) { return (unsigned long *)&dos_err_no; }
CRT int _get_errno(int *e) { *e = err_no; return 0; }
CRT int _set_errno(int e) { err_no = e; return 0; }
CRT char *strerror(int e)
{
    static char buf[40];
    switch (e) {
    case 0: return (char *)"No error";
    case 2: return (char *)"No such file or directory";
    case 9: return (char *)"Bad file descriptor";
    case 12: return (char *)"Not enough space";
    case 13: return (char *)"Permission denied";
    case 17: return (char *)"File exists";
    case 22: return (char *)"Invalid argument";
    case 33: return (char *)"Domain error";
    case 34: return (char *)"Result too large";
    }
    w_snprintf(buf, sizeof buf, "Unknown error %d", e);
    return buf;
}
CRT int strerror_s(char *b, size_t n, int e) { w_strncpy0(b, strerror(e), n); return 0; }
CRT wchar_t *_wcserror(int e) { static wchar_t b[64]; w_from_utf8(strerror(e), -1, b, 64); return b; }

/* ---- memory ----------------------------------------------------------------------------------- */

CRT void *malloc(size_t n) { void *p = HeapAlloc(GetProcessHeap(), 0, n); if (!p) err_no = 12; return p; }
CRT void *calloc(size_t c, size_t n)
{
    if (n && c > (size_t)-1 / n)
        return NULL;
    return HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, c * n);
}
CRT void free(void *p) { if (p) HeapFree(GetProcessHeap(), 0, p); }
CRT void *realloc(void *p, size_t n)
{
    if (!p)
        return malloc(n);
    if (!n) {
        free(p);
        return NULL;
    }
    return HeapReAlloc(GetProcessHeap(), 0, p, n);
}
CRT void *_recalloc(void *p, size_t c, size_t n)
{
    size_t old = p ? HeapSize(GetProcessHeap(), 0, p) : 0;
    char *q = realloc(p, c * n);
    if (q && c * n > old)
        memset(q + old, 0, c * n - old);
    return q;
}
CRT size_t _msize(void *p) { return HeapSize(GetProcessHeap(), 0, p); }
CRT void *_expand(void *p, size_t n) { return n <= _msize(p) ? p : NULL; }
CRT void *_aligned_malloc(size_t n, size_t a)
{
    if (a < 16)
        a = 16;
    char *raw = malloc(n + a + 8);
    if (!raw)
        return NULL;
    uintptr_t p = ((uintptr_t)raw + 8 + a - 1) & ~(uintptr_t)(a - 1);
    ((void **)p)[-1] = raw;
    return (void *)p;
}
CRT void _aligned_free(void *p) { if (p) free(((void **)p)[-1]); }
CRT void *_aligned_realloc(void *p, size_t n, size_t a)
{
    if (!p)
        return _aligned_malloc(n, a);
    void *q = _aligned_malloc(n, a);
    if (q) {
        size_t old = _msize(((void **)p)[-1]);
        memcpy(q, p, old < n ? old : n);
        _aligned_free(p);
    }
    return q;
}
CRT int _set_new_mode(int m) { return 0; }
CRT int _query_new_mode(void) { return 0; }
CRT int _callnewh(size_t n) { return 0; }
CRT int _heapchk(void) { return -2; }
CRT int _heapmin(void) { return 0; }

/* C++ new and delete, by their Microsoft names */
CRT void *op_new(size_t n) __asm__("??2@YAPEAX_K@Z");
CRT void *op_new(size_t n) { return malloc(n ? n : 1); }
CRT void *op_new_arr(size_t n) __asm__("??_U@YAPEAX_K@Z");
CRT void *op_new_arr(size_t n) { return malloc(n ? n : 1); }
CRT void op_delete(void *p) __asm__("??3@YAXPEAX@Z");
CRT void op_delete(void *p) { free(p); }
CRT void op_delete_arr(void *p) __asm__("??_V@YAXPEAX@Z");
CRT void op_delete_arr(void *p) { free(p); }
CRT void op_delete_sized(void *p, size_t n) __asm__("??3@YAXPEAX_K@Z");
CRT void op_delete_sized(void *p, size_t n) { free(p); }
CRT void op_delete_arr_sized(void *p, size_t n) __asm__("??_V@YAXPEAX_K@Z");
CRT void op_delete_arr_sized(void *p, size_t n) { free(p); }

/* ---- startup and exit ------------------------------------------------------------------------- */

static int argc_;
static char **argv_;
static wchar_t **wargv_;
static char **environ_;
static wchar_t **wenviron_;
CRT char *_acmdln;
CRT wchar_t *_wcmdln;
CRT int _fmode;
CRT int _commode;
CRT char **__initenv;
CRT wchar_t **__winitenv;
CRT int __argc;
CRT char **__argv;
CRT wchar_t **__wargv;
CRT char **_environ;
CRT wchar_t **_wenviron;
CRT char *_pgmptr;
CRT wchar_t *_wpgmptr;
CRT int _osver = 7601, _winver = 0x601, _winmajor = 6, _winminor = 1;

static void split_args(void)
{
    if (argv_)
        return;
    const char *cmd = GetCommandLineA();
    _acmdln = (char *)cmd;
    _wcmdln = GetCommandLineW();
    /* Microsoft's rules: spaces separate, quotes group, backslashes before a quote */
    int n = 0, cap = 8;
    char **v = malloc(cap * sizeof(char *));
    const char *s = cmd;
    while (v) {
        while (*s == ' ' || *s == '\t')
            s++;
        if (!*s)
            break;
        char *arg = malloc(strlen(s) + 1);
        int k = 0;
        BOOL q = FALSE;
        while (*s && (q || (*s != ' ' && *s != '\t'))) {
            int bs = 0;
            while (*s == '\\')
                bs++, s++;
            if (*s == '"') {
                for (int i = 0; i < bs / 2; i++)
                    arg[k++] = '\\';
                if (bs % 2) {
                    arg[k++] = '"';
                } else if (q && s[1] == '"') {
                    arg[k++] = '"';
                    s++;
                } else {
                    q = !q;
                }
                s++;
            } else {
                for (int i = 0; i < bs; i++)
                    arg[k++] = '\\';
                if (*s && (q || (*s != ' ' && *s != '\t')))
                    arg[k++] = *s++;
            }
        }
        arg[k] = 0;
        if (n + 2 > cap) {
            cap *= 2;
            v = realloc(v, cap * sizeof(char *));
            if (!v)
                break;
        }
        v[n++] = arg;
    }
    if (!v)
        return;
    v[n] = NULL;
    argv_ = v;
    argc_ = n;
    wargv_ = malloc((n + 1) * sizeof(wchar_t *));
    for (int i = 0; wargv_ && i < n; i++) {
        int len = (int)strlen(v[i]) + 1;
        wargv_[i] = malloc(len * 2);
        if (wargv_[i])
            w_from_utf8(v[i], -1, wargv_[i], len);
    }
    if (wargv_)
        wargv_[n] = NULL;
    /* the environment */
    char *env = GetEnvironmentStringsA();
    int ne = 0;
    for (char *e = env; *e; e += strlen(e) + 1)
        ne++;
    environ_ = malloc((ne + 1) * sizeof(char *));
    wenviron_ = malloc((ne + 1) * sizeof(wchar_t *));
    int i = 0;
    for (char *e = env; *e && environ_ && wenviron_; e += strlen(e) + 1, i++) {
        environ_[i] = e;
        int len = (int)strlen(e) + 1;
        wenviron_[i] = malloc(len * 2);
        if (wenviron_[i])
            w_from_utf8(e, -1, wenviron_[i], len);
    }
    if (environ_)
        environ_[i] = NULL;
    if (wenviron_)
        wenviron_[i] = NULL;
    __argc = argc_;
    __argv = argv_;
    __wargv = wargv_;
    _environ = __initenv = environ_;
    _wenviron = __winitenv = wenviron_;
    _pgmptr = argv_ && argc_ ? argv_[0] : (char *)"";
    _wpgmptr = wargv_ && argc_ ? wargv_[0] : (wchar_t *)L"";
}

typedef struct { int newmode; } startupinfo_t;
CRT int __getmainargs(int *argc, char ***argv, char ***env, int glob, startupinfo_t *si)
{
    split_args();
    *argc = argc_;
    *argv = argv_;
    *env = environ_;
    return 0;
}
CRT int __wgetmainargs(int *argc, wchar_t ***argv, wchar_t ***env, int glob, startupinfo_t *si)
{
    split_args();
    *argc = argc_;
    *argv = wargv_;
    *env = wenviron_;
    return 0;
}
CRT int *__p___argc(void) { split_args(); return &argc_; }
CRT char ***__p___argv(void) { split_args(); return &argv_; }
CRT wchar_t ***__p___wargv(void) { split_args(); return &wargv_; }
CRT char ***__p__environ(void) { split_args(); return &environ_; }
CRT wchar_t ***__p__wenviron(void) { split_args(); return &wenviron_; }
CRT char ***__p___initenv(void) { split_args(); return &__initenv; }
CRT char **__p__acmdln(void) { split_args(); return &_acmdln; }
CRT wchar_t **__p__wcmdln(void) { split_args(); return &_wcmdln; }
CRT int *__p__fmode(void) { return &_fmode; }
CRT int *__p__commode(void) { return &_commode; }
CRT char **__p__pgmptr(void) { split_args(); return &_pgmptr; }
CRT int _get_pgmptr(char **p) { split_args(); *p = _pgmptr; return 0; }
CRT int _get_wpgmptr(wchar_t **p) { split_args(); *p = _wpgmptr; return 0; }
CRT int _set_fmode(int m) { _fmode = m; return 0; }
CRT int _get_fmode(int *m) { *m = _fmode; return 0; }
CRT int _initialize_narrow_environment(void) { split_args(); return 0; }
CRT int _initialize_wide_environment(void) { split_args(); return 0; }
CRT int _configure_narrow_argv(int mode) { split_args(); return 0; }
CRT int _configure_wide_argv(int mode) { split_args(); return 0; }
CRT char **_get_initial_narrow_environment(void) { split_args(); return environ_; }
CRT wchar_t **_get_initial_wide_environment(void) { split_args(); return wenviron_; }
CRT void __set_app_type(int t) { }
CRT void _set_app_type(int t) { }
CRT void __setusermatherr(void *f) { }
CRT void _setusermatherr(void *f) { }
CRT int _seh_filter_exe(unsigned long code, void *info) { return 0; }
CRT int _seh_filter_dll(unsigned long code, void *info) { return 0; }
CRT int _XcptFilter(unsigned long code, void *info) { return 0; }
CRT void *_set_invalid_parameter_handler(void *h) { return NULL; }
CRT void *_get_invalid_parameter_handler(void) { return NULL; }
CRT void *_set_thread_local_invalid_parameter_handler(void *h) { return NULL; }
CRT void _crt_debugger_hook(int r) { }
CRT int _set_abort_behavior(int f, int m) { return 0; }
CRT int _CrtSetReportMode(int t, int m) { return 0; }
CRT int _CrtSetDbgFlag(int f) { return 0; }
CRT void *_set_purecall_handler(void *f) { return NULL; }
CRT unsigned _controlfp(unsigned v, unsigned m) { return 0x9001F; }
CRT int _controlfp_s(unsigned *cur, unsigned v, unsigned m) { if (cur) *cur = 0x9001F; return 0; }
CRT unsigned _control87(unsigned v, unsigned m) { return 0x9001F; }
CRT unsigned _clearfp(void) { return 0; }
CRT unsigned _statusfp(void) { return 0; }
CRT void _fpreset(void) { }
CRT int fegetenv(void *e) { return 0; }
CRT int fesetenv(const void *e) { return 0; }
CRT int feclearexcept(int e) { return 0; }
CRT int fetestexcept(int e) { return 0; }
CRT int fegetround(void) { return 0; }
CRT int fesetround(int r) { return 0; }
CRT void _lock(int n) { }
CRT void _unlock(int n) { }
CRT void _lock_file(void *f) { }
CRT void _unlock_file(void *f) { }
CRT int __uncaught_exception(void) { return 0; }
CRT int __uncaught_exceptions(void) { return 0; }

typedef void (*vfn_t)(void);
typedef int (*ifn_t)(void);
CRT void _initterm(vfn_t *a, vfn_t *b)
{
    for (; a < b; a++)
        if (*a)
            (*a)();
}
CRT int _initterm_e(ifn_t *a, ifn_t *b)
{
    for (; a < b; a++)
        if (*a) {
            int r = (*a)();
            if (r)
                return r;
        }
    return 0;
}

#define MAX_ATEXIT 64
static vfn_t at_exit[MAX_ATEXIT];
static int n_at_exit;
CRT int atexit(vfn_t f)
{
    if (n_at_exit >= MAX_ATEXIT)
        return -1;
    at_exit[n_at_exit++] = f;
    return 0;
}
CRT vfn_t _onexit(vfn_t f) { return atexit(f) ? NULL : f; }
CRT int _crt_atexit(vfn_t f) { return atexit(f); }
CRT int _crt_at_quick_exit(vfn_t f) { return 0; }
CRT int at_quick_exit(vfn_t f) { return 0; }
CRT vfn_t __dllonexit(vfn_t f, vfn_t **begin, vfn_t **end)
{
    if (!begin || !end || !*begin)
        return atexit(f) ? NULL : f;
    size_t n = *end - *begin;
    vfn_t *t = realloc(*begin, (n + 1) * sizeof(vfn_t));
    if (!t)
        return NULL;
    t[n] = f;
    *begin = t;
    *end = t + n + 1;
    return f;
}
typedef struct { vfn_t *first, *last, *end; } onexit_table_t;
CRT int _initialize_onexit_table(onexit_table_t *t)
{
    if (!t)
        return -1;
    t->first = t->last = t->end = NULL;
    return 0;
}
CRT int _register_onexit_function(onexit_table_t *t, vfn_t f)
{
    if (!t)
        return -1;
    if (t->last == t->end) {
        size_t n = t->last - t->first, cap = n ? n * 2 : 8;
        vfn_t *p = realloc(t->first, cap * sizeof(vfn_t));
        if (!p)
            return -1;
        t->first = p;
        t->last = p + n;
        t->end = p + cap;
    }
    *t->last++ = f;
    return 0;
}
CRT int _execute_onexit_table(onexit_table_t *t)
{
    if (!t || !t->first)
        return 0;
    vfn_t *first = t->first, *last = t->last;
    t->first = t->last = t->end = NULL;
    while (last > first) {
        last--;
        if (*last)
            (*last)();
    }
    free(first);
    return 0;
}

static void flush_all(void);
static BOOL exiting;
static void run_atexit(void)
{
    if (exiting)
        return;
    exiting = TRUE;
    while (n_at_exit > 0) {
        vfn_t f = at_exit[--n_at_exit];
        if (f)
            f();
    }
    flush_all();
}
CRT void exit(int code) __attribute__((noreturn));
CRT void exit(int code)
{
    run_atexit();
    ExitProcess(code);
}
CRT void _exit(int code) __attribute__((noreturn));
CRT void _exit(int code) { flush_all(); ExitProcess(code); }
CRT void _Exit(int code) { _exit(code); }
CRT void quick_exit(int code) { _exit(code); }
CRT void _cexit(void) { run_atexit(); }
CRT void _c_exit(void) { flush_all(); }
CRT void abort(void) __attribute__((noreturn));
CRT void abort(void)
{
    flush_all();
    box("This program has asked to end in an unusual way (abort).", "Microsoft Visual C++ Runtime Library");
    ExitProcess(3);
}
CRT void _amsg_exit(int code)
{
    char m[64];
    w_snprintf(m, sizeof m, "Runtime error R60%02d.", code);
    box(m, "Microsoft Visual C++ Runtime Library");
    ExitProcess(255);
}
CRT void terminate(void) { abort(); }
CRT void __std_terminate(void) { abort(); }
CRT void _invalid_parameter_noinfo(void) { }
CRT void _invalid_parameter_noinfo_noreturn(void) { abort(); }
CRT void _invalid_parameter(const wchar_t *e, const wchar_t *f, const wchar_t *file, unsigned line, uintptr_t r) { }
CRT void _invoke_watson(const wchar_t *e, const wchar_t *f, const wchar_t *file, unsigned line, uintptr_t r) { abort(); }
CRT int _purecall(void) { abort(); }
CRT void __report_rangecheckfailure(void) { abort(); }
CRT void __security_init_cookie(void) { }
CRT void __security_check_cookie(uintptr_t c) { }
CRT void __report_gsfailure(uintptr_t c) { abort(); }

typedef void (*sig_t)(int);
static sig_t sig_handlers[32];
CRT sig_t signal(int s, sig_t h)
{
    if (s < 0 || s >= 32)
        return (sig_t)-1;
    sig_t old = sig_handlers[s];
    sig_handlers[s] = h;
    return old;
}
CRT int raise(int s)
{
    if (s >= 0 && s < 32 && sig_handlers[s] && sig_handlers[s] != (sig_t)1) {
        sig_handlers[s](s);
        return 0;
    }
    if (s == 22)                            /* SIGABRT */
        abort();
    exit(3);
}
CRT void *__pxcptinfoptrs(void) { static void *p; return &p; }
CRT int *__fpecode(void) { static int c; return &c; }

/* exceptions: the handlers say "not here", so an exception ends the program */
CRT int __C_specific_handler(void *rec, void *frame, void *ctx, void *disp) { return 1; }
CRT int __CxxFrameHandler3(void *rec, void *frame, void *ctx, void *disp) { return 1; }
CRT int __CxxFrameHandler4(void *rec, void *frame, void *ctx, void *disp) { return 1; }
CRT int __GSHandlerCheck(void *rec, void *frame, void *ctx, void *disp) { return 1; }
CRT int __GSHandlerCheck_EH4(void *rec, void *frame, void *ctx, void *disp) { return 1; }
CRT void _CxxThrowException(void *obj, void *info) __attribute__((noreturn));
CRT void _CxxThrowException(void *obj, void *info)
{
    box("The program threw a C++ exception, which RibOS cannot handle yet, and has to close.", "Microsoft Visual C++ Runtime Library");
    ExitProcess(3);
}
CRT int __std_type_info_compare(const void *a, const void *b)
{
    const char *x = ((const char *const *)a)[1], *y = ((const char *const *)b)[1];
    return a == b ? 0 : strcmp(x + 1, y + 1);
}
CRT const char *__std_type_info_name(void *data, void *list) { return ((const char **)data)[1] + 1; }
CRT void __std_type_info_destroy_list(void *list) { }
CRT size_t __std_type_info_hash(const void *d)
{
    const char *s = ((const char *const *)d)[1] + 1;
    size_t h = 14695981039346656037ULL;
    for (; *s; s++)
        h = (h ^ (unsigned char)*s) * 1099511628211ULL;
    return h;
}
typedef struct { const char *what; BOOL own; } exc_data_t;
CRT void __std_exception_copy(const exc_data_t *from, exc_data_t *to)
{
    if (from->own && from->what) {
        char *s = malloc(strlen(from->what) + 1);
        if (s)
            strcpy(s, from->what);
        to->what = s;
        to->own = s != NULL;
    } else {
        *to = *from;
    }
}
CRT void __std_exception_destroy(exc_data_t *d)
{
    if (d->own)
        free((void *)d->what);
    d->what = NULL;
    d->own = FALSE;
}
CRT void *__current_exception(void) { static void *p; return &p; }
CRT void *__current_exception_context(void) { static void *p; return &p; }
CRT int *__processing_throw(void) { static int p; return &p; }

/* setjmp / longjmp: the jmp_buf is Microsoft's ARM64 layout (x19-x28, fp, lr, sp, d8-d15) */
__asm__(
    ".globl _setjmp\n.globl _setjmpex\n.globl setjmp\n.globl longjmp\n"
    "_setjmp:\n_setjmpex:\nsetjmp:\n"
    "    stp x19, x20, [x0, #16]\n"
    "    stp x21, x22, [x0, #32]\n"
    "    stp x23, x24, [x0, #48]\n"
    "    stp x25, x26, [x0, #64]\n"
    "    stp x27, x28, [x0, #80]\n"
    "    stp x29, x30, [x0, #96]\n"
    "    mov x2, sp\n"
    "    str x2, [x0, #112]\n"
    "    mrs x2, fpcr\n"
    "    str w2, [x0, #120]\n"
    "    mrs x2, fpsr\n"
    "    str w2, [x0, #124]\n"
    "    stp d8, d9, [x0, #128]\n"
    "    stp d10, d11, [x0, #144]\n"
    "    stp d12, d13, [x0, #160]\n"
    "    stp d14, d15, [x0, #176]\n"
    "    mov w0, #0\n"
    "    ret\n"
    "longjmp:\n"
    "    ldp x19, x20, [x0, #16]\n"
    "    ldp x21, x22, [x0, #32]\n"
    "    ldp x23, x24, [x0, #48]\n"
    "    ldp x25, x26, [x0, #64]\n"
    "    ldp x27, x28, [x0, #80]\n"
    "    ldp x29, x30, [x0, #96]\n"
    "    ldr x2, [x0, #112]\n"
    "    mov sp, x2\n"
    "    ldr w2, [x0, #120]\n"
    "    msr fpcr, x2\n"
    "    ldr w2, [x0, #124]\n"
    "    msr fpsr, x2\n"
    "    ldp d8, d9, [x0, #128]\n"
    "    ldp d10, d11, [x0, #144]\n"
    "    ldp d12, d13, [x0, #160]\n"
    "    ldp d14, d15, [x0, #176]\n"
    "    cmp w1, #0\n"
    "    csinc w0, w1, wzr, ne\n"
    "    br x30\n"
    ".section .drectve\n"
    ".ascii \" -export:_setjmp -export:_setjmpex -export:setjmp -export:longjmp\"\n"
    ".text\n");

/* ---- numbers from text ----------------------------------------------------------------------- */

CRT unsigned long long strtoull(const char *s, char **end, int base)
{
    const char *p = s;
    while (isspace((unsigned char)*p))
        p++;
    BOOL neg = FALSE;
    if (*p == '+' || *p == '-')
        neg = *p++ == '-';
    if ((base == 0 || base == 16) && p[0] == '0' && (p[1] == 'x' || p[1] == 'X') && isxdigit((unsigned char)p[2])) {
        p += 2;
        base = 16;
    } else if (base == 0) {
        base = *p == '0' ? 8 : 10;
    }
    unsigned long long v = 0;
    const char *start = p;
    for (;; p++) {
        int d = isdigit((unsigned char)*p) ? *p - '0' : isalpha((unsigned char)*p) ? tolower((unsigned char)*p) - 'a' + 10 : 99;
        if (d >= base)
            break;
        v = v * base + d;
    }
    if (end)
        *end = (char *)(p == start ? s : p);
    return neg ? -v : v;
}
CRT long long strtoll(const char *s, char **end, int base) { return (long long)strtoull(s, end, base); }
CRT long strtol(const char *s, char **end, int base)
{
    long long v = strtoll(s, end, base);
    if (v > 0x7FFFFFFFLL) { err_no = 34; return 0x7FFFFFFF; }
    if (v < -0x80000000LL) { err_no = 34; return (long)-0x80000000LL; }
    return (long)v;
}
CRT unsigned long strtoul(const char *s, char **end, int base) { return (unsigned long)strtoull(s, end, base); }
CRT long long _strtoi64(const char *s, char **end, int base) { return strtoll(s, end, base); }
CRT unsigned long long _strtoui64(const char *s, char **end, int base) { return strtoull(s, end, base); }
CRT int atoi(const char *s) { return (int)strtol(s, NULL, 10); }
CRT long atol(const char *s) { return strtol(s, NULL, 10); }
CRT long long atoll(const char *s) { return strtoll(s, NULL, 10); }
CRT long long _atoi64(const char *s) { return strtoll(s, NULL, 10); }

static double pow10i(int e)
{
    double r = 1, b = 10;
    BOOL neg = e < 0;
    if (neg)
        e = -e;
    while (e) {
        if (e & 1)
            r *= b;
        b *= b;
        e >>= 1;
    }
    return neg ? 1 / r : r;
}

CRT double strtod(const char *s, char **end)
{
    const char *p = s;
    while (isspace((unsigned char)*p))
        p++;
    BOOL neg = FALSE;
    if (*p == '+' || *p == '-')
        neg = *p++ == '-';
    if (!_strnicmp(p, "inf", 3)) {
        p += !_strnicmp(p, "infinity", 8) ? 8 : 3;
        if (end)
            *end = (char *)p;
        return neg ? -__builtin_inf() : __builtin_inf();
    }
    if (!_strnicmp(p, "nan", 3)) {
        if (end)
            *end = (char *)p + 3;
        return __builtin_nan("");
    }
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
        char *e;
        double v = (double)strtoull(p, &e, 16);
        if (end)
            *end = e;
        return neg ? -v : v;
    }
    unsigned long long m = 0;
    int digits = 0, exp = 0;
    BOOL any = FALSE;
    for (; isdigit((unsigned char)*p); p++, any = TRUE) {
        if (digits < 19) {
            m = m * 10 + (*p - '0');
            if (m)
                digits++;
        } else {
            exp++;
        }
    }
    if (*p == '.') {
        p++;
        for (; isdigit((unsigned char)*p); p++, any = TRUE)
            if (digits < 19) {
                m = m * 10 + (*p - '0');
                if (m)
                    digits++;
                exp--;
            }
    }
    if (!any) {
        if (end)
            *end = (char *)s;
        return 0;
    }
    if (*p == 'e' || *p == 'E') {
        const char *q = p + 1;
        BOOL eneg = FALSE;
        if (*q == '+' || *q == '-')
            eneg = *q++ == '-';
        if (isdigit((unsigned char)*q)) {
            int e = 0;
            for (; isdigit((unsigned char)*q); q++)
                if (e < 10000)
                    e = e * 10 + (*q - '0');
            exp += eneg ? -e : e;
            p = q;
        }
    }
    if (end)
        *end = (char *)p;
    double v = (double)m;
    if (exp < -300) {
        v *= pow10i(-300);
        exp += 300;
    }
    v *= pow10i(exp);
    return neg ? -v : v;
}
CRT float strtof(const char *s, char **end) { return (float)strtod(s, end); }
CRT long double strtold(const char *s, char **end) { return strtod(s, end); }
CRT double atof(const char *s) { return strtod(s, NULL); }
CRT double _atof_l(const char *s, void *l) { return strtod(s, NULL); }
CRT double _strtod_l(const char *s, char **e, void *l) { return strtod(s, e); }

static void wide_to_narrow_num(const wchar_t *s, char *buf, int n)
{
    int i = 0;
    for (; s[i] && i < n - 1; i++)
        buf[i] = s[i] < 128 ? (char)s[i] : '?';
    buf[i] = 0;
}
CRT long wcstol(const wchar_t *s, wchar_t **end, int base)
{
    char b[64], *e;
    wide_to_narrow_num(s, b, sizeof b);
    long v = strtol(b, &e, base);
    if (end)
        *end = (wchar_t *)s + (e - b);
    return v;
}
CRT unsigned long wcstoul(const wchar_t *s, wchar_t **end, int base)
{
    char b[64], *e;
    wide_to_narrow_num(s, b, sizeof b);
    unsigned long v = strtoul(b, &e, base);
    if (end)
        *end = (wchar_t *)s + (e - b);
    return v;
}
CRT long long wcstoll(const wchar_t *s, wchar_t **end, int base)
{
    char b[64], *e;
    wide_to_narrow_num(s, b, sizeof b);
    long long v = strtoll(b, &e, base);
    if (end)
        *end = (wchar_t *)s + (e - b);
    return v;
}
CRT unsigned long long wcstoull(const wchar_t *s, wchar_t **end, int base)
{
    char b[64], *e;
    wide_to_narrow_num(s, b, sizeof b);
    unsigned long long v = strtoull(b, &e, base);
    if (end)
        *end = (wchar_t *)s + (e - b);
    return v;
}
CRT double wcstod(const wchar_t *s, wchar_t **end)
{
    char b[64], *e;
    wide_to_narrow_num(s, b, sizeof b);
    double v = strtod(b, &e);
    if (end)
        *end = (wchar_t *)s + (e - b);
    return v;
}
CRT int _wtoi(const wchar_t *s) { return (int)wcstol(s, NULL, 10); }
CRT long _wtol(const wchar_t *s) { return wcstol(s, NULL, 10); }
CRT double _wtof(const wchar_t *s) { return wcstod(s, NULL); }
CRT long long _wtoi64(const wchar_t *s) { return wcstoll(s, NULL, 10); }

static char *utoa(unsigned long long v, char *buf, int radix, BOOL neg)
{
    char tmp[70];
    int n = 0;
    if (radix < 2 || radix > 36)
        radix = 10;
    do {
        int d = (int)(v % radix);
        tmp[n++] = (char)(d < 10 ? '0' + d : 'a' + d - 10);
        v /= radix;
    } while (v);
    int o = 0;
    if (neg)
        buf[o++] = '-';
    while (n)
        buf[o++] = tmp[--n];
    buf[o] = 0;
    return buf;
}
CRT char *_itoa(int v, char *b, int r) { return utoa(r == 10 && v < 0 ? -(long long)v : (unsigned)v, b, r, r == 10 && v < 0); }
CRT char *_ltoa(long v, char *b, int r) { return _itoa((int)v, b, r); }
CRT char *_ultoa(unsigned long v, char *b, int r) { return utoa(v, b, r, FALSE); }
CRT char *_i64toa(long long v, char *b, int r) { return utoa(r == 10 && v < 0 ? -(unsigned long long)v : (unsigned long long)v, b, r, r == 10 && v < 0); }
CRT char *_ui64toa(unsigned long long v, char *b, int r) { return utoa(v, b, r, FALSE); }
CRT int _itoa_s(int v, char *b, size_t n, int r) { char t[40]; _itoa(v, t, r); return strcpy_s(b, n, t); }
CRT int _ltoa_s(long v, char *b, size_t n, int r) { return _itoa_s((int)v, b, n, r); }
CRT int _i64toa_s(long long v, char *b, size_t n, int r) { char t[70]; _i64toa(v, t, r); return strcpy_s(b, n, t); }
CRT int _ui64toa_s(unsigned long long v, char *b, size_t n, int r) { char t[70]; _ui64toa(v, t, r); return strcpy_s(b, n, t); }
CRT char *itoa(int v, char *b, int r) { return _itoa(v, b, r); }
CRT wchar_t *_itow(int v, wchar_t *b, int r) { char t[40]; _itoa(v, t, r); w_from_utf8(t, -1, b, 40); return b; }
CRT int _itow_s(int v, wchar_t *b, size_t n, int r) { char t[40]; _itoa(v, t, r); w_from_utf8(t, -1, b, (int)n); return 0; }
CRT char *_gcvt(double v, int digits, char *buf) { w_snprintf(buf, 64, "%.*g", digits, v); return buf; }
CRT char *_fcvt(double v, int d, int *dec, int *sign)
{
    static char buf[80];
    *sign = v < 0;
    if (v < 0)
        v = -v;
    w_snprintf(buf, sizeof buf, "%.*f", d, v);
    char *dot = strchr(buf, '.');
    *dec = dot ? (int)(dot - buf) : (int)strlen(buf);
    if (dot)
        memmove(dot, dot + 1, strlen(dot));
    return buf;
}

CRT int abs(int v) { return v < 0 ? -v : v; }
CRT long labs(long v) { return v < 0 ? -v : v; }
CRT long long llabs(long long v) { return v < 0 ? -v : v; }
CRT long long _abs64(long long v) { return v < 0 ? -v : v; }
CRT div_t div(int a, int b) { div_t r = { a / b, a % b }; return r; }
CRT ldiv_t ldiv(long a, long b) { ldiv_t r = { a / b, a % b }; return r; }

static unsigned long rand_seed = 1;
CRT void srand(unsigned s) { rand_seed = s; }
CRT int rand(void)
{
    rand_seed = rand_seed * 214013 + 2531011;
    return (int)((rand_seed >> 16) & 0x7FFF);
}
CRT int rand_s(unsigned *v) { *v = (unsigned)SYS0(SYS_RANDOM); return 0; }

static void swap_bytes(char *a, char *b, size_t n)
{
    while (n--) {
        char t = *a;
        *a++ = *b;
        *b++ = t;
    }
}
CRT void qsort(void *base, size_t n, size_t size, int (*cmp)(const void *, const void *))
{
    /* heap sort: no recursion, n log n */
    char *b = base;
    if (n < 2)
        return;
    for (size_t start = n / 2; start-- > 0;) {
        size_t root = start;
        for (;;) {
            size_t child = root * 2 + 1;
            if (child >= n)
                break;
            if (child + 1 < n && cmp(b + child * size, b + (child + 1) * size) < 0)
                child++;
            if (cmp(b + root * size, b + child * size) >= 0)
                break;
            swap_bytes(b + root * size, b + child * size, size);
            root = child;
        }
    }
    for (size_t end = n - 1; end > 0; end--) {
        swap_bytes(b, b + end * size, size);
        size_t root = 0;
        for (;;) {
            size_t child = root * 2 + 1;
            if (child >= end)
                break;
            if (child + 1 < end && cmp(b + child * size, b + (child + 1) * size) < 0)
                child++;
            if (cmp(b + root * size, b + child * size) >= 0)
                break;
            swap_bytes(b + root * size, b + child * size, size);
            root = child;
        }
    }
}
typedef int (*cmp_s_t)(void *, const void *, const void *);
static cmp_s_t qs_cmp;
static void *qs_ctx;
static int qs_tramp(const void *a, const void *b) { return qs_cmp(qs_ctx, a, b); }
CRT void qsort_s(void *base, size_t n, size_t size, cmp_s_t cmp, void *ctx)
{
    qs_cmp = cmp;
    qs_ctx = ctx;
    qsort(base, n, size, qs_tramp);
}
CRT void *bsearch(const void *key, const void *base, size_t n, size_t size, int (*cmp)(const void *, const void *))
{
    size_t lo = 0, hi = n;
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        const char *p = (const char *)base + mid * size;
        int c = cmp(key, p);
        if (!c)
            return (void *)p;
        if (c < 0)
            hi = mid;
        else
            lo = mid + 1;
    }
    return NULL;
}
CRT void *_lfind(const void *key, const void *base, unsigned *n, unsigned size, int (*cmp)(const void *, const void *))
{
    for (unsigned i = 0; i < *n; i++)
        if (!cmp(key, (const char *)base + i * size))
            return (char *)base + i * size;
    return NULL;
}

CRT char *getenv(const char *name)
{
    static char vals[8][256];
    static int k;
    char *v = vals[k++ & 7];
    DWORD n = GetEnvironmentVariableA(name, v, 256);
    return n && n < 256 ? v : NULL;
}
CRT wchar_t *_wgetenv(const wchar_t *name)
{
    static wchar_t vals[4][256];
    static int k;
    wchar_t *v = vals[k++ & 3];
    DWORD n = GetEnvironmentVariableW(name, v, 256);
    return n && n < 256 ? v : NULL;
}
CRT int getenv_s(size_t *len, char *buf, size_t n, const char *name)
{
    char *v = getenv(name);
    *len = v ? strlen(v) + 1 : 0;
    if (v && buf && n >= *len)
        strcpy(buf, v);
    else if (buf && n)
        buf[0] = 0;
    return 0;
}
CRT int _dupenv_s(char **out, size_t *len, const char *name)
{
    char *v = getenv(name);
    *out = NULL;
    if (len)
        *len = 0;
    if (!v)
        return 0;
    *out = malloc(strlen(v) + 1);
    if (*out)
        strcpy(*out, v);
    if (len)
        *len = strlen(v) + 1;
    return 0;
}
CRT int _putenv(const char *s)
{
    char n[64];
    const char *eq = strchr(s, '=');
    if (!eq || eq - s >= 63)
        return -1;
    memcpy(n, s, eq - s);
    n[eq - s] = 0;
    return SetEnvironmentVariableA(n, eq[1] ? eq + 1 : NULL) ? 0 : -1;
}
CRT int _putenv_s(const char *n, const char *v) { return SetEnvironmentVariableA(n, v && *v ? v : NULL) ? 0 : -1; }
CRT int system(const char *cmd)
{
    if (!cmd)
        return 0;
    STARTUPINFOA si = { sizeof si };
    PROCESS_INFORMATION pi;
    return CreateProcessA(NULL, (LPSTR)cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi) ? 0 : -1;
}
CRT int _wsystem(const wchar_t *cmd)
{
    char c[512];
    if (!cmd)
        return 0;
    w_to_utf8(cmd, -1, c, sizeof c);
    return system(c);
}

/* ---- stdio -------------------------------------------------------------------------------- *
 * FILE is Microsoft's old _iobuf (so __iob_func()[1] is stdout); the real
 * state is in streams[], indexed by _file. */

typedef struct {
    char *_ptr;
    int _cnt;
    char *_base;
    int _flag;
    int _file;
    int _charbuf;
    int _bufsiz;
    char *_tmpfname;
} FILE;

#define MAX_STREAMS 32
typedef struct {
    BOOL used;
    HANDLE h;
    BOOL rd, wr, append, text, eof, err, console_in;
    int unget;
    char obuf[512];
    int on;
} stream_t;
static stream_t streams[MAX_STREAMS];
CRT FILE _iob[MAX_STREAMS];
static BOOL io_ready;

static void io_init(void)
{
    if (io_ready)
        return;
    io_ready = TRUE;
    for (int i = 0; i < 3; i++) {
        streams[i].used = TRUE;
        streams[i].h = GetStdHandle(i == 0 ? STD_INPUT_HANDLE : i == 1 ? STD_OUTPUT_HANDLE : STD_ERROR_HANDLE);
        streams[i].rd = i == 0;
        streams[i].wr = i != 0;
        streams[i].text = TRUE;
        streams[i].console_in = i == 0;
        streams[i].unget = -1;
        _iob[i]._file = i;
        _iob[i]._flag = i == 0 ? 1 : 2;
    }
}

CRT FILE *__iob_func(void) { io_init(); return _iob; }
CRT FILE *__acrt_iob_func(unsigned i) { io_init(); return &_iob[i < MAX_STREAMS ? i : 0]; }
CRT FILE *__p__iob(void) { io_init(); return _iob; }

static stream_t *S(FILE *f)
{
    io_init();
    if (!f || f < _iob || f >= _iob + MAX_STREAMS)
        return NULL;
    stream_t *s = &streams[f - _iob];
    return s->used ? s : NULL;
}

static int s_flush(stream_t *s)
{
    if (s->on) {
        DWORD w;
        BOOL ok = WriteFile(s->h, s->obuf, s->on, &w, NULL);
        s->on = 0;
        if (!ok) {
            s->err = TRUE;
            return -1;
        }
    }
    return 0;
}

static void flush_all(void)
{
    for (int i = 0; i < MAX_STREAMS; i++)
        if (streams[i].used)
            s_flush(&streams[i]);
}

static int s_write(stream_t *s, const char *p, size_t n)
{
    if (!s || !s->wr) {
        if (s)
            s->err = TRUE;
        return -1;
    }
    if (s->append && !s->on)
        SetFilePointer(s->h, 0, NULL, FILE_END);
    for (size_t i = 0; i < n; i++) {
        char c = p[i];
        if (c == '\n' && s->text && s != &streams[1] && s != &streams[2]) {
            if (s->on >= (int)sizeof s->obuf - 1 && s_flush(s))
                return -1;
            s->obuf[s->on++] = '\r';
        }
        if (s->on >= (int)sizeof s->obuf && s_flush(s))
            return -1;
        s->obuf[s->on++] = c;
    }
    /* the console: show each line as it is finished */
    if (s == &streams[1] || s == &streams[2])
        if (memchr(p, '\n', n) || s == &streams[2])
            s_flush(s);
    return (int)n;
}

static int s_getc(stream_t *s)
{
    if (!s || !s->rd)
        return -1;
    if (s->unget >= 0) {
        int c = s->unget;
        s->unget = -1;
        return c;
    }
    if (s->console_in)
        s_flush(&streams[1]);
    for (;;) {
        unsigned char c;
        DWORD got = 0;
        if (!ReadFile(s->h, &c, 1, &got, NULL) || !got) {
            s->eof = TRUE;
            return -1;
        }
        if (c == '\r' && s->text)
            continue;
        return c;
    }
}

CRT FILE *_fdopen_internal(HANDLE h, const char *mode);
static FILE *open_stream(HANDLE h, const char *mode)
{
    io_init();
    for (int i = 3; i < MAX_STREAMS; i++)
        if (!streams[i].used) {
            stream_t *s = &streams[i];
            memset(s, 0, sizeof *s);
            s->used = TRUE;
            s->h = h;
            s->rd = strchr(mode, 'r') || strchr(mode, '+');
            s->wr = strchr(mode, 'w') || strchr(mode, 'a') || strchr(mode, '+');
            s->append = strchr(mode, 'a') != NULL;
            s->text = !strchr(mode, 'b');
            s->unget = -1;
            memset(&_iob[i], 0, sizeof _iob[i]);
            _iob[i]._file = i;
            _iob[i]._flag = (s->rd ? 1 : 0) | (s->wr ? 2 : 0);
            return &_iob[i];
        }
    err_no = 24;
    return NULL;
}

CRT FILE *fopen(const char *path, const char *mode)
{
    DWORD access = 0, disp;
    BOOL plus = strchr(mode, '+') != NULL;
    switch (mode[0]) {
    case 'r': access = GENERIC_READ | (plus ? GENERIC_WRITE : 0); disp = OPEN_EXISTING; break;
    case 'w': access = GENERIC_WRITE | (plus ? GENERIC_READ : 0); disp = CREATE_ALWAYS; break;
    case 'a': access = GENERIC_WRITE | (plus ? GENERIC_READ : 0); disp = OPEN_ALWAYS; break;
    default: err_no = 22; return NULL;
    }
    HANDLE h = CreateFileA(path, access, 3, NULL, disp, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        err_no = 2;
        return NULL;
    }
    FILE *f = open_stream(h, mode);
    if (!f)
        CloseHandle(h);
    return f;
}
CRT FILE *_wfopen(const wchar_t *path, const wchar_t *mode)
{
    char p[260], m[16];
    w_to_utf8(path, -1, p, sizeof p);
    w_to_utf8(mode, -1, m, sizeof m);
    return fopen(p, m);
}
CRT int fopen_s(FILE **f, const char *path, const char *mode) { *f = fopen(path, mode); return *f ? 0 : err_no; }
CRT int _wfopen_s(FILE **f, const wchar_t *path, const wchar_t *mode) { *f = _wfopen(path, mode); return *f ? 0 : err_no; }
CRT FILE *_fsopen(const char *path, const char *mode, int sh) { return fopen(path, mode); }
CRT FILE *_wfsopen(const wchar_t *path, const wchar_t *mode, int sh) { return _wfopen(path, mode); }
CRT FILE *freopen(const char *path, const char *mode, FILE *f)
{
    stream_t *s = S(f);
    if (!s)
        return NULL;
    s_flush(s);
    if (f - _iob >= 3)
        CloseHandle(s->h);
    FILE *n = fopen(path, mode);
    if (!n)
        return NULL;
    if (n != f) {
        streams[f - _iob] = streams[n - _iob];
        streams[n - _iob].used = FALSE;
        streams[f - _iob].console_in = FALSE;
    }
    return f;
}
CRT int freopen_s(FILE **out, const char *path, const char *mode, FILE *f) { *out = freopen(path, mode, f); return *out ? 0 : err_no; }

CRT int fclose(FILE *f)
{
    stream_t *s = S(f);
    if (!s)
        return -1;
    int r = s_flush(s);
    if (f - _iob >= 3) {
        CloseHandle(s->h);
        s->used = FALSE;
    }
    return r;
}
CRT int _fcloseall(void)
{
    int n = 0;
    for (int i = 3; i < MAX_STREAMS; i++)
        if (streams[i].used)
            fclose(&_iob[i]), n++;
    return n;
}
CRT int fflush(FILE *f)
{
    if (!f) {
        flush_all();
        return 0;
    }
    stream_t *s = S(f);
    if (!s)
        return -1;
    int r = s_flush(s);
    FlushFileBuffers(s->h);
    return r;
}
CRT int _flushall(void) { flush_all(); return 0; }
CRT size_t fwrite(const void *p, size_t size, size_t n, FILE *f)
{
    if (!size || !n)
        return 0;
    int r = s_write(S(f), p, size * n);
    return r < 0 ? 0 : n;
}
CRT size_t fread(void *p, size_t size, size_t n, FILE *f)
{
    stream_t *s = S(f);
    if (!s || !size)
        return 0;
    char *d = p;
    size_t total = size * n, got = 0;
    if (s->unget >= 0 && total) {
        d[got++] = (char)s->unget;
        s->unget = -1;
    }
    if (s->wr)
        s_flush(s);
    if (!s->text || !s->console_in) {
        while (got < total) {
            DWORD k = 0;
            if (!ReadFile(s->h, d + got, (DWORD)(total - got), &k, NULL) || !k) {
                s->eof = TRUE;
                break;
            }
            if (s->text) {                  /* drop \r */
                DWORD o = 0;
                for (DWORD i = 0; i < k; i++)
                    if (d[got + i] != '\r')
                        d[got + o++] = d[got + i];
                k = o;
            }
            got += k;
        }
    } else {
        while (got < total) {
            int c = s_getc(s);
            if (c < 0)
                break;
            d[got++] = (char)c;
        }
    }
    return got / size;
}
CRT int fputc(int c, FILE *f) { char ch = (char)c; return s_write(S(f), &ch, 1) == 1 ? (unsigned char)c : -1; }
CRT int putc(int c, FILE *f) { return fputc(c, f); }
CRT int _fputc_nolock(int c, FILE *f) { return fputc(c, f); }
CRT int putchar(int c) { io_init(); return fputc(c, &_iob[1]); }
CRT int fputs(const char *s, FILE *f) { return s_write(S(f), s, strlen(s)) < 0 ? -1 : 0; }
CRT int puts(const char *s)
{
    io_init();
    if (s_write(&streams[1], s, strlen(s)) < 0)
        return -1;
    return s_write(&streams[1], "\n", 1) < 0 ? -1 : 0;
}
CRT int _flsbuf(int c, FILE *f) { return fputc(c, f); }
CRT int fgetc(FILE *f) { return s_getc(S(f)); }
CRT int getc(FILE *f) { return fgetc(f); }
CRT int _fgetc_nolock(FILE *f) { return fgetc(f); }
CRT int _filbuf(FILE *f) { return fgetc(f); }
CRT int getchar(void) { io_init(); return fgetc(&_iob[0]); }
CRT int _getch(void) { return getchar(); }
CRT int _getche(void) { return getchar(); }
CRT int _kbhit(void) { return 0; }
CRT int _putch(int c) { return putchar(c); }
CRT int ungetc(int c, FILE *f)
{
    stream_t *s = S(f);
    if (!s || c < 0)
        return -1;
    s->unget = (unsigned char)c;
    s->eof = FALSE;
    return c;
}
CRT char *fgets(char *buf, int n, FILE *f)
{
    stream_t *s = S(f);
    if (!s || n <= 0)
        return NULL;
    int k = 0;
    while (k < n - 1) {
        int c = s_getc(s);
        if (c < 0)
            break;
        buf[k++] = (char)c;
        if (c == '\n')
            break;
    }
    if (!k)
        return NULL;
    buf[k] = 0;
    return buf;
}
CRT char *gets_s(char *buf, size_t n)
{
    io_init();
    if (!fgets(buf, (int)n, &_iob[0]))
        return NULL;
    size_t k = strlen(buf);
    if (k && buf[k - 1] == '\n')
        buf[k - 1] = 0;
    return buf;
}
CRT char *gets(char *buf) { return gets_s(buf, 4096); }
CRT wint_t fgetwc(FILE *f) { int c = fgetc(f); return c < 0 ? 0xFFFF : (wint_t)c; }
CRT wint_t getwc(FILE *f) { return fgetwc(f); }
CRT wint_t getwchar(void) { io_init(); return fgetwc(&_iob[0]); }
CRT wint_t fputwc(wchar_t c, FILE *f)
{
    char b[4];
    int n = w_to_utf8(&c, 1, b, sizeof b);
    return s_write(S(f), b, n) < 0 ? 0xFFFF : c;
}
CRT wint_t putwc(wchar_t c, FILE *f) { return fputwc(c, f); }
CRT wint_t putwchar(wchar_t c) { io_init(); return fputwc(c, &_iob[1]); }
CRT wint_t ungetwc(wint_t c, FILE *f) { return ungetc(c, f) < 0 ? 0xFFFF : c; }
CRT int fputws(const wchar_t *s, FILE *f)
{
    char b[1024];
    int n = w_to_utf8(s, -1, b, sizeof b);
    return s_write(S(f), b, n) < 0 ? -1 : 0;
}
CRT int _putws(const wchar_t *s) { io_init(); fputws(s, &_iob[1]); return putchar('\n') < 0 ? -1 : 0; }
CRT wchar_t *fgetws(wchar_t *buf, int n, FILE *f)
{
    char tmp[1024];
    if (!fgets(tmp, n < 1024 ? n : 1024, f))
        return NULL;
    w_from_utf8(tmp, -1, buf, n);
    return buf;
}
CRT int fseek(FILE *f, long off, int how)
{
    stream_t *s = S(f);
    if (!s)
        return -1;
    s_flush(s);
    s->unget = -1;
    s->eof = FALSE;
    return SetFilePointer(s->h, off, NULL, how) == INVALID_SET_FILE_POINTER ? -1 : 0;
}
CRT int _fseeki64(FILE *f, long long off, int how) { return fseek(f, (long)off, how); }
CRT long ftell(FILE *f)
{
    stream_t *s = S(f);
    if (!s)
        return -1;
    s_flush(s);
    long p = (long)SetFilePointer(s->h, 0, NULL, FILE_CURRENT);
    return s->unget >= 0 ? p - 1 : p;
}
CRT long long _ftelli64(FILE *f) { return ftell(f); }
CRT void rewind(FILE *f) { fseek(f, 0, 0); stream_t *s = S(f); if (s) s->err = FALSE; }
CRT int fgetpos(FILE *f, long long *p) { *p = ftell(f); return 0; }
CRT int fsetpos(FILE *f, const long long *p) { return fseek(f, (long)*p, 0); }
CRT int feof(FILE *f) { stream_t *s = S(f); return s && s->eof && s->unget < 0; }
CRT int ferror(FILE *f) { stream_t *s = S(f); return s && s->err; }
CRT void clearerr(FILE *f) { stream_t *s = S(f); if (s) s->eof = s->err = FALSE; }
CRT int setvbuf(FILE *f, char *b, int m, size_t n) { return 0; }
CRT void setbuf(FILE *f, char *b) { }
CRT int _fileno(FILE *f) { io_init(); return f ? (int)(f - _iob) : -1; }
CRT int _isatty(int fd) { return fd >= 0 && fd < 3; }
CRT int _setmode(int fd, int mode)
{
    if (fd < 0 || fd >= MAX_STREAMS)
        return -1;
    int old = streams[fd].text ? 0x4000 : 0x8000;
    streams[fd].text = (mode & 0x4000) != 0 || (mode & 0x20000) != 0;
    return old;
}
CRT intptr_t _get_osfhandle(int fd) { io_init(); return fd >= 0 && fd < MAX_STREAMS && streams[fd].used ? (intptr_t)streams[fd].h : -1; }
CRT int _open_osfhandle(intptr_t h, int flags)
{
    FILE *f = open_stream((HANDLE)h, (flags & 1) ? "wb" : (flags & 2) ? "r+b" : "rb");
    return f ? (int)(f - _iob) : -1;
}
CRT FILE *_fdopen(int fd, const char *mode) { io_init(); return fd >= 0 && fd < MAX_STREAMS && streams[fd].used ? &_iob[fd] : NULL; }
CRT FILE *_wfdopen(int fd, const wchar_t *mode) { return _fdopen(fd, NULL); }
CRT void perror(const char *s)
{
    io_init();
    if (s && *s) {
        fputs(s, &_iob[2]);
        fputs(": ", &_iob[2]);
    }
    fputs(strerror(err_no), &_iob[2]);
    fputc('\n', &_iob[2]);
}
CRT FILE *tmpfile(void)
{
    char name[64];
    static int n;
    CreateDirectoryA("C:\\Temp", NULL);
    w_snprintf(name, sizeof name, "C:\\Temp\\tmp%d.tmp", n++);
    return fopen(name, "w+b");
}
CRT char *tmpnam(char *buf)
{
    static char b[64];
    static int n;
    char *o = buf ? buf : b;
    w_snprintf(o, 64, "C:\\Temp\\t%d.tmp", n++);
    return o;
}

/* low-level files: _open and friends, numbered like the streams */
CRT int _open(const char *path, int flags, ...)
{
    char mode[4] = "rb";
    int acc = flags & 3;
    if (acc == 1) strcpy(mode, (flags & 8) ? "ab" : "wb");
    if (acc == 2) strcpy(mode, (flags & 0x100) ? "w+b" : "r+b");
    if ((flags & 0x100) && acc == 0) strcpy(mode, "w+b");
    if (flags & 0x4000)
        mode[1] = 't';
    FILE *f = fopen(path, mode);
    return f ? (int)(f - _iob) : -1;
}
CRT int _wopen(const wchar_t *path, int flags, ...)
{
    char p[260];
    w_to_utf8(path, -1, p, sizeof p);
    return _open(p, flags);
}
CRT int _sopen(const char *path, int flags, int sh, ...) { return _open(path, flags); }
CRT int _sopen_s(int *fd, const char *path, int flags, int sh, int pm) { *fd = _open(path, flags); return *fd < 0 ? err_no : 0; }
CRT int _wsopen_s(int *fd, const wchar_t *path, int flags, int sh, int pm) { *fd = _wopen(path, flags); return *fd < 0 ? err_no : 0; }
CRT int _close(int fd) { io_init(); return fd >= 0 && fd < MAX_STREAMS ? fclose(&_iob[fd]) : -1; }
CRT int _read(int fd, void *buf, unsigned n) { io_init(); return fd >= 0 && fd < MAX_STREAMS ? (int)fread(buf, 1, n, &_iob[fd]) : -1; }
CRT int _write(int fd, const void *buf, unsigned n) { io_init(); return fd >= 0 && fd < MAX_STREAMS ? (int)fwrite(buf, 1, n, &_iob[fd]) : -1; }
CRT long _lseek(int fd, long off, int how) { io_init(); return fd >= 0 && fd < MAX_STREAMS && !fseek(&_iob[fd], off, how) ? ftell(&_iob[fd]) : -1; }
CRT long long _lseeki64(int fd, long long off, int how) { return _lseek(fd, (long)off, how); }
CRT long _tell(int fd) { return _lseek(fd, 0, 1); }
CRT int _eof(int fd) { io_init(); return fd >= 0 && fd < MAX_STREAMS ? feof(&_iob[fd]) : -1; }
CRT long _filelength(int fd)
{
    io_init();
    return fd >= 0 && fd < MAX_STREAMS && streams[fd].used ? (long)GetFileSize(streams[fd].h, NULL) : -1;
}
CRT int _commit(int fd) { io_init(); return fd >= 0 && fd < MAX_STREAMS ? fflush(&_iob[fd]) : -1; }
CRT int _dup(int fd) { return fd; }
CRT int _dup2(int a, int b) { return 0; }
CRT int _chsize(int fd, long n) { return 0; }
CRT int _locking(int fd, int m, long n) { return 0; }
CRT int _pipe(int *fds, unsigned n, int m) { return -1; }

/* files and folders by name */
CRT int remove(const char *p) { return DeleteFileA(p) ? 0 : (err_no = 2, -1); }
CRT int _unlink(const char *p) { return remove(p); }
CRT int _wremove(const wchar_t *p) { return DeleteFileW(p) ? 0 : -1; }
CRT int _wunlink(const wchar_t *p) { return _wremove(p); }
CRT int rename(const char *a, const char *b)
{
    if (!CopyFileA(a, b, FALSE))
        return err_no = 2, -1;
    return DeleteFileA(a) ? 0 : -1;
}
CRT int _wrename(const wchar_t *a, const wchar_t *b)
{
    char x[260], y[260];
    w_to_utf8(a, -1, x, sizeof x);
    w_to_utf8(b, -1, y, sizeof y);
    return rename(x, y);
}
CRT int _mkdir(const char *p) { return CreateDirectoryA(p, NULL) ? 0 : (err_no = 17, -1); }
CRT int _wmkdir(const wchar_t *p) { return CreateDirectoryW(p, NULL) ? 0 : -1; }
CRT int _rmdir(const char *p) { return RemoveDirectoryA(p) ? 0 : -1; }
CRT int _chdir(const char *p) { return SetCurrentDirectoryA(p) ? 0 : (err_no = 2, -1); }
CRT int _wchdir(const wchar_t *p) { return SetCurrentDirectoryW(p) ? 0 : -1; }
CRT char *_getcwd(char *buf, int n)
{
    if (!buf) {
        n = 260;
        buf = malloc(n);
        if (!buf)
            return NULL;
    }
    GetCurrentDirectoryA(n, buf);
    return buf;
}
CRT wchar_t *_wgetcwd(wchar_t *buf, int n)
{
    if (!buf) {
        n = 260;
        buf = malloc(n * 2);
        if (!buf)
            return NULL;
    }
    GetCurrentDirectoryW(n, buf);
    return buf;
}
CRT char *_getdcwd(int d, char *buf, int n) { return _getcwd(buf, n); }
CRT int _getdrive(void) { return 3; }
CRT char *_fullpath(char *out, const char *path, size_t n)
{
    if (!out) {
        n = 260;
        out = malloc(n);
        if (!out)
            return NULL;
    }
    return GetFullPathNameA(path, (DWORD)n, out, NULL) ? out : NULL;
}
CRT wchar_t *_wfullpath(wchar_t *out, const wchar_t *path, size_t n)
{
    if (!out) {
        n = 260;
        out = malloc(n * 2);
        if (!out)
            return NULL;
    }
    return GetFullPathNameW(path, (DWORD)n, out, NULL) ? out : NULL;
}
CRT int _access(const char *p, int mode) { return GetFileAttributesA(p) == INVALID_FILE_ATTRIBUTES ? (err_no = 2, -1) : 0; }
CRT int _waccess(const wchar_t *p, int mode) { return GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES ? -1 : 0; }
CRT int _access_s(const char *p, int mode) { return _access(p, mode) ? 2 : 0; }
CRT int _chmod(const char *p, int m) { return _access(p, 0); }
CRT void _splitpath(const char *path, char *drive, char *dir, char *fname, char *ext)
{
    const char *p = path;
    if (drive) drive[0] = 0;
    if (p[0] && p[1] == ':') {
        if (drive) { drive[0] = p[0]; drive[1] = ':'; drive[2] = 0; }
        p += 2;
    }
    const char *slash = NULL, *dot = NULL;
    for (const char *q = p; *q; q++) {
        if (*q == '\\' || *q == '/') slash = q, dot = NULL;
        else if (*q == '.') dot = q;
    }
    const char *base = slash ? slash + 1 : p;
    if (dir) {
        size_t n = base - p;
        memcpy(dir, p, n);
        dir[n] = 0;
    }
    const char *e = dot ? dot : base + strlen(base);
    if (fname) {
        memcpy(fname, base, e - base);
        fname[e - base] = 0;
    }
    if (ext)
        strcpy(ext, dot ? dot : "");
}
CRT int _splitpath_s(const char *path, char *d, size_t dn, char *di, size_t din, char *f, size_t fn, char *e, size_t en)
{
    _splitpath(path, d, di, f, e);
    return 0;
}
CRT void _makepath(char *out, const char *d, const char *dir, const char *f, const char *e)
{
    out[0] = 0;
    if (d && *d) { strcat(out, d); if (!strchr(d, ':')) strcat(out, ":"); }
    if (dir && *dir) { strcat(out, dir); char l = dir[strlen(dir) - 1]; if (l != '\\' && l != '/') strcat(out, "\\"); }
    if (f) strcat(out, f);
    if (e && *e) { if (*e != '.') strcat(out, "."); strcat(out, e); }
}
CRT int _makepath_s(char *out, size_t n, const char *d, const char *dir, const char *f, const char *e)
{
    _makepath(out, d, dir, f, e);
    return 0;
}

struct _finddata64i32_t { unsigned attrib; long long time_create, time_access, time_write; unsigned long size; char name[260]; };
CRT intptr_t _findfirst64i32(const char *spec, struct _finddata64i32_t *fd)
{
    WIN32_FIND_DATAA w;
    HANDLE h = FindFirstFileA(spec, &w);
    if (h == INVALID_HANDLE_VALUE) {
        err_no = 2;
        return -1;
    }
    fd->attrib = w.dwFileAttributes;
    fd->size = w.nFileSizeLow;
    fd->time_create = fd->time_access = fd->time_write = 0;
    strcpy(fd->name, w.cFileName);
    return (intptr_t)h;
}
CRT int _findnext64i32(intptr_t h, struct _finddata64i32_t *fd)
{
    WIN32_FIND_DATAA w;
    if (!FindNextFileA((HANDLE)h, &w))
        return -1;
    fd->attrib = w.dwFileAttributes;
    fd->size = w.nFileSizeLow;
    strcpy(fd->name, w.cFileName);
    return 0;
}
CRT intptr_t _findfirst(const char *spec, struct _finddata64i32_t *fd) { return _findfirst64i32(spec, fd); }
CRT int _findnext(intptr_t h, struct _finddata64i32_t *fd) { return _findnext64i32(h, fd); }
CRT int _findclose(intptr_t h) { return FindClose((HANDLE)h) ? 0 : -1; }

struct stat64i32 { unsigned dev; unsigned short ino, mode; short nlink, uid, gid; unsigned rdev; long size;
                   long long atime, mtime, ctime; };
static int do_stat(DWORD attr, long size, struct stat64i32 *st)
{
    memset(st, 0, sizeof *st);
    st->mode = (attr & FILE_ATTRIBUTE_DIRECTORY) ? 0x41FF : 0x81B6;
    st->nlink = 1;
    st->size = size;
    st->dev = st->rdev = 2;
    return 0;
}
CRT int _stat64i32(const char *p, struct stat64i32 *st)
{
    DWORD a = GetFileAttributesA(p);
    if (a == INVALID_FILE_ATTRIBUTES) {
        err_no = 2;
        return -1;
    }
    long size = 0;
    if (!(a & FILE_ATTRIBUTE_DIRECTORY)) {
        HANDLE h = CreateFileA(p, GENERIC_READ, 1, NULL, OPEN_EXISTING, 0, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            size = (long)GetFileSize(h, NULL);
            CloseHandle(h);
        }
    }
    return do_stat(a, size, st);
}
CRT int _stat(const char *p, struct stat64i32 *st) { return _stat64i32(p, st); }
CRT int _stat64(const char *p, struct stat64i32 *st) { return _stat64i32(p, st); }
CRT int _wstat64i32(const wchar_t *p, struct stat64i32 *st) { char a[260]; w_to_utf8(p, -1, a, sizeof a); return _stat64i32(a, st); }
CRT int _fstat64i32(int fd, struct stat64i32 *st) { return do_stat(0, _filelength(fd), st); }
CRT int _fstat(int fd, struct stat64i32 *st) { return _fstat64i32(fd, st); }
CRT int _fstat64(int fd, struct stat64i32 *st) { return _fstat64i32(fd, st); }

/* ---- printf ------------------------------------------------------------------------------ */

static void file_out(void *ctx, const char *s, int n) { s_write(ctx, s, n); }

CRT int vfprintf(FILE *f, const char *fmt, va_list ap)
{
    stream_t *s = S(f);
    if (!s)
        return -1;
    return w_format(file_out, s, fmt, ap, 0);
}
CRT int fprintf(FILE *f, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vfprintf(f, fmt, ap);
    va_end(ap);
    return r;
}
CRT int vprintf(const char *fmt, va_list ap) { io_init(); return vfprintf(&_iob[1], fmt, ap); }
CRT int printf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vprintf(fmt, ap);
    va_end(ap);
    return r;
}
CRT int _vsnprintf(char *buf, size_t n, const char *fmt, va_list ap)
{
    int r = w_vsnprintf(buf, n, fmt, ap);
    if ((size_t)r >= n) {
        if (n)
            buf[n - 1] = fmt[0] ? buf[n - 1] : 0;
        return -1;                          /* Microsoft's old meaning: it did not fit */
    }
    return r;
}
CRT int vsnprintf(char *buf, size_t n, const char *fmt, va_list ap) { return w_vsnprintf(buf, n, fmt, ap); }
CRT int vsprintf(char *buf, const char *fmt, va_list ap) { return w_vsnprintf(buf, 1 << 30, fmt, ap); }
CRT int _vscprintf(const char *fmt, va_list ap) { return w_vsnprintf(NULL, 0, fmt, ap); }
CRT int vsprintf_s(char *buf, size_t n, const char *fmt, va_list ap) { return w_vsnprintf(buf, n, fmt, ap); }
CRT int vsnprintf_s(char *buf, size_t n, size_t c, const char *fmt, va_list ap) { return w_vsnprintf(buf, n < c + 1 ? n : c + 1, fmt, ap); }
CRT int _vsnprintf_s(char *buf, size_t n, size_t c, const char *fmt, va_list ap) { return vsnprintf_s(buf, n, c, fmt, ap); }
CRT int sprintf(char *buf, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = w_vsnprintf(buf, 1 << 30, fmt, ap);
    va_end(ap);
    return r;
}
CRT int sprintf_s(char *buf, size_t n, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = w_vsnprintf(buf, n, fmt, ap);
    va_end(ap);
    return r;
}
CRT int snprintf(char *buf, size_t n, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = w_vsnprintf(buf, n, fmt, ap);
    va_end(ap);
    return r;
}
CRT int _snprintf(char *buf, size_t n, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = _vsnprintf(buf, n, fmt, ap);
    va_end(ap);
    return r;
}
CRT int _snprintf_s(char *buf, size_t n, size_t c, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vsnprintf_s(buf, n, c, fmt, ap);
    va_end(ap);
    return r;
}
CRT int _scprintf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = w_vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    return r;
}
CRT int fprintf_s(FILE *f, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vfprintf(f, fmt, ap);
    va_end(ap);
    return r;
}
CRT int printf_s(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vprintf(fmt, ap);
    va_end(ap);
    return r;
}

/* the wide ones: the format is converted to UTF-8, %s means a wide string */
typedef struct { wchar_t *out; size_t n, used; } wsb_t;
static void wsb_out(void *ctx, const char *s, int n)
{
    wsb_t *b = ctx;
    wchar_t tmp[256];
    while (n > 0) {
        int k = n > 200 ? 200 : n;
        int m = w_from_utf8(s, k, tmp, 256);
        for (int i = 0; i < m; i++, b->used++)
            if (b->out && b->used < b->n - 1)
                b->out[b->used] = tmp[i];
        s += k;
        n -= k;
    }
}
static int wformat(wchar_t *buf, size_t n, const wchar_t *fmt, va_list ap)
{
    char f[1024];
    w_to_utf8(fmt, -1, f, sizeof f);
    wsb_t b = { buf, n, 0 };
    int r = w_format(wsb_out, &b, f, ap, 1);
    if (buf && n)
        buf[b.used < n ? b.used : n - 1] = 0;
    (void)r;
    return (int)b.used;
}
CRT int _vsnwprintf(wchar_t *buf, size_t n, const wchar_t *fmt, va_list ap)
{
    int r = wformat(buf, n, fmt, ap);
    return (size_t)r >= n ? -1 : r;
}
CRT int vswprintf(wchar_t *buf, size_t n, const wchar_t *fmt, va_list ap) { return wformat(buf, n, fmt, ap); }
CRT int _vswprintf(wchar_t *buf, const wchar_t *fmt, va_list ap) { return wformat(buf, 1 << 28, fmt, ap); }
CRT int vswprintf_s(wchar_t *buf, size_t n, const wchar_t *fmt, va_list ap) { return wformat(buf, n, fmt, ap); }
CRT int _vscwprintf(const wchar_t *fmt, va_list ap) { return wformat(NULL, 0, fmt, ap); }
CRT int _snwprintf(wchar_t *buf, size_t n, const wchar_t *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = _vsnwprintf(buf, n, fmt, ap);
    va_end(ap);
    return r;
}
CRT int swprintf(wchar_t *buf, size_t n, const wchar_t *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = wformat(buf, n, fmt, ap);
    va_end(ap);
    return r;
}
CRT int _swprintf(wchar_t *buf, const wchar_t *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = wformat(buf, 1 << 28, fmt, ap);
    va_end(ap);
    return r;
}
CRT int swprintf_s(wchar_t *buf, size_t n, const wchar_t *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = wformat(buf, n, fmt, ap);
    va_end(ap);
    return r;
}
CRT int _snwprintf_s(wchar_t *buf, size_t n, size_t c, const wchar_t *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = wformat(buf, n < c + 1 ? n : c + 1, fmt, ap);
    va_end(ap);
    return r;
}
CRT int vfwprintf(FILE *f, const wchar_t *fmt, va_list ap)
{
    char fm[1024];
    stream_t *s = S(f);
    if (!s)
        return -1;
    w_to_utf8(fmt, -1, fm, sizeof fm);
    return w_format(file_out, s, fm, ap, 1);
}
CRT int fwprintf(FILE *f, const wchar_t *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vfwprintf(f, fmt, ap);
    va_end(ap);
    return r;
}
CRT int vwprintf(const wchar_t *fmt, va_list ap) { io_init(); return vfwprintf(&_iob[1], fmt, ap); }
CRT int wprintf(const wchar_t *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vwprintf(fmt, ap);
    va_end(ap);
    return r;
}

/* the Universal CRT's entry points behind printf and friends */
CRT int __stdio_common_vfprintf(unsigned long long opt, FILE *f, const char *fmt, void *loc, va_list ap) { return vfprintf(f, fmt, ap); }
CRT int __stdio_common_vfprintf_s(unsigned long long opt, FILE *f, const char *fmt, void *loc, va_list ap) { return vfprintf(f, fmt, ap); }
CRT int __stdio_common_vfprintf_p(unsigned long long opt, FILE *f, const char *fmt, void *loc, va_list ap) { return vfprintf(f, fmt, ap); }
CRT int __stdio_common_vsprintf(unsigned long long opt, char *buf, size_t n, const char *fmt, void *loc, va_list ap)
{
    int r = w_vsnprintf(buf, buf ? n : 0, fmt, ap);
    if (buf && (size_t)r >= n && !(opt & 2))
        return -1;
    return r;
}
CRT int __stdio_common_vsprintf_s(unsigned long long opt, char *buf, size_t n, const char *fmt, void *loc, va_list ap)
{
    int r = w_vsnprintf(buf, n, fmt, ap);
    return (size_t)r >= n ? -1 : r;
}
CRT int __stdio_common_vsnprintf_s(unsigned long long opt, char *buf, size_t n, size_t c, const char *fmt, void *loc, va_list ap)
{
    size_t lim = n < c + 1 ? n : c + 1;
    int r = w_vsnprintf(buf, lim, fmt, ap);
    return (size_t)r >= lim ? -1 : r;
}
CRT int __stdio_common_vfwprintf(unsigned long long opt, FILE *f, const wchar_t *fmt, void *loc, va_list ap) { return vfwprintf(f, fmt, ap); }
CRT int __stdio_common_vfwprintf_s(unsigned long long opt, FILE *f, const wchar_t *fmt, void *loc, va_list ap) { return vfwprintf(f, fmt, ap); }
CRT int __stdio_common_vswprintf(unsigned long long opt, wchar_t *buf, size_t n, const wchar_t *fmt, void *loc, va_list ap)
{
    int r = wformat(buf, buf ? n : 0, fmt, ap);
    if (buf && (size_t)r >= n && !(opt & 2))
        return -1;
    return r;
}
CRT int __stdio_common_vswprintf_s(unsigned long long opt, wchar_t *buf, size_t n, const wchar_t *fmt, void *loc, va_list ap)
{
    int r = wformat(buf, n, fmt, ap);
    return (size_t)r >= n ? -1 : r;
}
CRT int __stdio_common_vsnwprintf_s(unsigned long long opt, wchar_t *buf, size_t n, size_t c, const wchar_t *fmt, void *loc, va_list ap)
{
    size_t lim = n < c + 1 ? n : c + 1;
    int r = wformat(buf, lim, fmt, ap);
    return (size_t)r >= lim ? -1 : r;
}
CRT unsigned long long *__local_stdio_printf_options(void) { static unsigned long long o; return &o; }
CRT unsigned long long *__local_stdio_scanf_options(void) { static unsigned long long o; return &o; }

/* ---- scanf ---------------------------------------------------------------------------------- */

typedef struct { int (*get)(void *); void (*unget)(void *, int); void *ctx; int count; } src_t;

static int sget(src_t *s) { int c = s->get(s->ctx); if (c >= 0) s->count++; return c; }
static void sunget(src_t *s, int c) { if (c >= 0) { s->unget(s->ctx, c); s->count--; } }

static int vscan(src_t *in, const char *fmt, va_list ap)
{
    int assigned = 0;
    BOOL any_input = FALSE;
    while (*fmt) {
        if (isspace((unsigned char)*fmt)) {
            int c;
            while ((c = sget(in)) >= 0 && isspace(c))
                ;
            sunget(in, c);
            fmt++;
            continue;
        }
        if (*fmt != '%' || fmt[1] == '%') {
            int want = *fmt == '%' ? '%' : (unsigned char)*fmt;
            fmt += *fmt == '%' ? 2 : 1;
            int c = sget(in);
            if (c != want) {
                sunget(in, c);
                return assigned ? assigned : (c < 0 && !any_input ? -1 : assigned);
            }
            continue;
        }
        fmt++;
        BOOL skip = FALSE;
        if (*fmt == '*')
            skip = TRUE, fmt++;
        int width = 0;
        while (isdigit((unsigned char)*fmt))
            width = width * 10 + (*fmt++ - '0');
        int size = 0;                       /* 1 h, 2 hh, 3 l, 4 ll */
        for (;;) {
            if (*fmt == 'h') { size = size == 1 ? 2 : 1; fmt++; }
            else if (*fmt == 'l') { size = size == 3 ? 4 : 3; fmt++; }
            else if (*fmt == 'L' || *fmt == 'j' || *fmt == 'z' || *fmt == 't') { size = 4; fmt++; }
            else if (*fmt == 'I' && fmt[1] == '6' && fmt[2] == '4') { size = 4; fmt += 3; }
            else break;
        }
        char conv = *fmt++;
        if (!width)
            width = 1 << 30;
        int c;
        if (conv != 'c' && conv != '[' && conv != 'n') {
            while ((c = sget(in)) >= 0 && isspace(c))
                ;
            sunget(in, c);
        }
        char buf[512];
        int n = 0;
        switch (conv) {
        case 'd': case 'i': case 'u': case 'x': case 'X': case 'o': case 'p': {
            int base = conv == 'x' || conv == 'X' || conv == 'p' ? 16 : conv == 'o' ? 8 : conv == 'i' ? 0 : 10;
            while (n < width && n < 500 && (c = sget(in)) >= 0) {
                BOOL ok = isxdigit(c) || ((c == '-' || c == '+') && n == 0) || ((c == 'x' || c == 'X') && n >= 1 && buf[n - 1] == '0');
                if (ok && base == 10 && isalpha(c))
                    ok = FALSE;
                if (!ok) {
                    sunget(in, c);
                    break;
                }
                buf[n++] = (char)c;
            }
            buf[n] = 0;
            if (!n || (n == 1 && (buf[0] == '-' || buf[0] == '+')))
                return assigned ? assigned : (c < 0 ? -1 : 0);
            any_input = TRUE;
            unsigned long long v = strtoull(buf, NULL, base);
            if (!skip) {
                void *p = va_arg(ap, void *);
                if (conv == 'p') *(void **)p = (void *)(uintptr_t)v;
                else if (size == 2) *(char *)p = (char)v;
                else if (size == 1) *(short *)p = (short)v;
                else if (size == 4) *(long long *)p = (long long)v;
                else if (size == 3) *(long *)p = (long)v;
                else *(int *)p = (int)v;
                assigned++;
            }
            break;
        }
        case 'f': case 'e': case 'g': case 'E': case 'G': case 'a': {
            while (n < width && n < 500 && (c = sget(in)) >= 0) {
                if (!(isdigit(c) || c == '.' || c == 'e' || c == 'E' || ((c == '-' || c == '+') && (n == 0 || buf[n - 1] == 'e' || buf[n - 1] == 'E')))) {
                    sunget(in, c);
                    break;
                }
                buf[n++] = (char)c;
            }
            buf[n] = 0;
            if (!n)
                return assigned ? assigned : (c < 0 ? -1 : 0);
            any_input = TRUE;
            double v = strtod(buf, NULL);
            if (!skip) {
                if (size == 3 || size == 4)
                    *va_arg(ap, double *) = v;
                else
                    *va_arg(ap, float *) = (float)v;
                assigned++;
            }
            break;
        }
        case 's': case 'S': {
            char *out = skip ? NULL : va_arg(ap, char *);
            BOOL wide = conv == 'S' || size == 3;
            while (n < width && (c = sget(in)) >= 0 && !isspace(c)) {
                if (out) {
                    if (wide)
                        ((wchar_t *)out)[n] = (wchar_t)c;
                    else
                        out[n] = (char)c;
                }
                n++;
            }
            if (c >= 0 && isspace(c))
                sunget(in, c);
            if (!n)
                return assigned ? assigned : -1;
            any_input = TRUE;
            if (out) {
                if (wide)
                    ((wchar_t *)out)[n] = 0;
                else
                    out[n] = 0;
                assigned++;
            }
            break;
        }
        case 'c': {
            char *out = skip ? NULL : va_arg(ap, char *);
            if (width == 1 << 30)
                width = 1;
            for (; n < width; n++) {
                c = sget(in);
                if (c < 0)
                    return assigned ? assigned : -1;
                if (out) {
                    if (size == 3)
                        ((wchar_t *)out)[n] = (wchar_t)c;
                    else
                        out[n] = (char)c;
                }
            }
            any_input = TRUE;
            if (out)
                assigned++;
            break;
        }
        case '[': {
            BOOL neg = FALSE;
            char set[256] = { 0 };
            if (*fmt == '^')
                neg = TRUE, fmt++;
            if (*fmt == ']')
                set[(unsigned char)']'] = 1, fmt++;
            while (*fmt && *fmt != ']') {
                if (fmt[1] == '-' && fmt[2] && fmt[2] != ']') {
                    for (int k = (unsigned char)fmt[0]; k <= (unsigned char)fmt[2]; k++)
                        set[k] = 1;
                    fmt += 3;
                } else {
                    set[(unsigned char)*fmt++] = 1;
                }
            }
            if (*fmt == ']')
                fmt++;
            char *out = skip ? NULL : va_arg(ap, char *);
            while (n < width && (c = sget(in)) >= 0 && (set[c & 255] != 0) != neg) {
                if (out)
                    out[n] = (char)c;
                n++;
            }
            if (c >= 0 && (set[c & 255] != 0) == neg)
                sunget(in, c);
            if (!n)
                return assigned ? assigned : (c < 0 ? -1 : 0);
            any_input = TRUE;
            if (out) {
                out[n] = 0;
                assigned++;
            }
            break;
        }
        case 'n':
            if (!skip)
                *va_arg(ap, int *) = in->count;
            break;
        default:
            return assigned;
        }
    }
    return assigned;
}

typedef struct { const char *s; size_t n, pos; } strsrc_t;
static int str_get(void *c) { strsrc_t *s = c; return s->pos < s->n && s->s[s->pos] ? (unsigned char)s->s[s->pos++] : -1; }
static void str_unget(void *c, int ch) { strsrc_t *s = c; if (s->pos) s->pos--; }
static int file_get(void *c) { return s_getc(c); }
static void file_unget(void *c, int ch) { ((stream_t *)c)->unget = ch; }

CRT int vsscanf(const char *str, const char *fmt, va_list ap)
{
    strsrc_t s = { str, (size_t)-1, 0 };
    src_t in = { str_get, str_unget, &s, 0 };
    return vscan(&in, fmt, ap);
}
CRT int sscanf(const char *str, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vsscanf(str, fmt, ap);
    va_end(ap);
    return r;
}
CRT int sscanf_s(const char *str, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vsscanf(str, fmt, ap);
    va_end(ap);
    return r;
}
CRT int vfscanf(FILE *f, const char *fmt, va_list ap)
{
    stream_t *s = S(f);
    if (!s)
        return -1;
    src_t in = { file_get, file_unget, s, 0 };
    return vscan(&in, fmt, ap);
}
CRT int fscanf(FILE *f, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vfscanf(f, fmt, ap);
    va_end(ap);
    return r;
}
CRT int scanf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    io_init();
    int r = vfscanf(&_iob[0], fmt, ap);
    va_end(ap);
    return r;
}
CRT int scanf_s(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    io_init();
    int r = vfscanf(&_iob[0], fmt, ap);
    va_end(ap);
    return r;
}
CRT int fscanf_s(FILE *f, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vfscanf(f, fmt, ap);
    va_end(ap);
    return r;
}
CRT int __stdio_common_vsscanf(unsigned long long opt, const char *str, size_t n, const char *fmt, void *loc, va_list ap)
{
    strsrc_t s = { str, n, 0 };
    src_t in = { str_get, str_unget, &s, 0 };
    return vscan(&in, fmt, ap);
}
CRT int __stdio_common_vfscanf(unsigned long long opt, FILE *f, const char *fmt, void *loc, va_list ap) { return vfscanf(f, fmt, ap); }
CRT int swscanf(const wchar_t *str, const wchar_t *fmt, ...)
{
    char s[512], f[256];
    w_to_utf8(str, -1, s, sizeof s);
    w_to_utf8(fmt, -1, f, sizeof f);
    va_list ap;
    va_start(ap, fmt);
    int r = vsscanf(s, f, ap);
    va_end(ap);
    return r;
}

/* ---- maths -------------------------------------------------------------------------------- */

#define PI 3.14159265358979323846
static inline uint64_t dbits(double v) { uint64_t b; memcpy(&b, &v, 8); return b; }
static inline double bitsd(uint64_t b) { double v; memcpy(&v, &b, 8); return v; }

CRT double fabs(double v) { return __builtin_fabs(v); }
CRT double sqrt(double v) { return __builtin_sqrt(v); }
CRT double floor(double v) { return __builtin_floor(v); }
CRT double ceil(double v) { return __builtin_ceil(v); }
CRT double trunc(double v) { return __builtin_trunc(v); }
CRT double round(double v) { return __builtin_round(v); }
CRT double rint(double v) { return __builtin_rint(v); }
CRT double nearbyint(double v) { return __builtin_rint(v); }
CRT long lround(double v) { return (long)__builtin_round(v); }
CRT long long llround(double v) { return (long long)__builtin_round(v); }
CRT long lrint(double v) { return (long)__builtin_rint(v); }
CRT long long llrint(double v) { return (long long)__builtin_rint(v); }
CRT double fmin(double a, double b) { return a < b ? a : b; }
CRT double fmax(double a, double b) { return a > b ? a : b; }
CRT double copysign(double a, double b) { return __builtin_copysign(a, b); }
CRT double _copysign(double a, double b) { return __builtin_copysign(a, b); }
CRT int _isnan(double v) { return v != v; }
CRT int _finite(double v) { return v == v && v != __builtin_inf() && v != -__builtin_inf(); }
CRT short _dclass(double v) { return v != v ? 2 : !_finite(v) ? 1 : v == 0 ? 0 : -1; }
CRT int _dtest(double *v) { return _dclass(*v); }
CRT int _fdtest(float *v) { double d = *v; return _dclass(d); }
CRT short _fdclass(float v) { return _dclass(v); }
CRT int _dsign(double v) { return (dbits(v) >> 63) != 0; }

CRT double ldexp(double v, int e)
{
    while (e > 1000) { v *= 0x1p1000; e -= 1000; }
    while (e < -1000) { v *= 0x1p-1000; e += 1000; }
    return v * bitsd((uint64_t)(e + 1023) << 52);
}
CRT double scalbn(double v, int e) { return ldexp(v, e); }
CRT double frexp(double v, int *e)
{
    if (v == 0 || v != v || !_finite(v)) {
        *e = 0;
        return v;
    }
    uint64_t b = dbits(v);
    int ex = (int)((b >> 52) & 0x7FF);
    if (!ex) {                              /* subnormal */
        v *= 0x1p64;
        b = dbits(v);
        ex = (int)((b >> 52) & 0x7FF) - 64;
    }
    *e = ex - 1022;
    return bitsd((b & ~(0x7FFULL << 52)) | (1022ULL << 52));
}
CRT double modf(double v, double *ip)
{
    double t = __builtin_trunc(v);
    *ip = t;
    return v - t;
}
CRT double fmod(double a, double b)
{
    if (b == 0 || a != a || b != b)
        return __builtin_nan("");
    double q = __builtin_trunc(a / b);
    double r = a - q * b;
    if ((r < 0) != (a < 0) && r != 0)
        r += a < 0 ? -__builtin_fabs(b) : __builtin_fabs(b);
    return r;
}
CRT double remainder(double a, double b) { return a - __builtin_rint(a / b) * b; }

CRT double exp(double x)
{
    if (x != x)
        return x;
    if (x > 709.78)
        return __builtin_inf();
    if (x < -745.2)
        return 0;
    double k = __builtin_round(x / 0.69314718055994530942);
    double r = x - k * 0.6931471803691238164901733398 - k * 1.9082149292705877e-10;
    double t = 1, s = 1;
    for (int i = 1; i <= 14; i++) {
        t *= r / i;
        s += t;
    }
    return ldexp(s, (int)k);
}
CRT double log(double x)
{
    if (x != x || x < 0)
        return __builtin_nan("");
    if (x == 0)
        return -__builtin_inf();
    if (!_finite(x))
        return x;
    int e;
    double m = frexp(x, &e);                /* [0.5, 1) */
    if (m < 0.70710678118654752440) {
        m *= 2;
        e--;
    }
    double s = (m - 1) / (m + 1), s2 = s * s, t = s, sum = 0;
    for (int i = 1; i < 40; i += 2) {
        sum += t / i;
        t *= s2;
    }
    return 2 * sum + e * 0.69314718055994530942;
}
CRT double log10(double x) { return log(x) * 0.43429448190325182765; }
CRT double log2(double x) { return log(x) * 1.44269504088896340736; }
CRT double log1p(double x) { return __builtin_fabs(x) < 1e-5 ? x - x * x / 2 + x * x * x / 3 : log(1 + x); }
CRT double expm1(double x) { return __builtin_fabs(x) < 1e-5 ? x + x * x / 2 + x * x * x / 6 : exp(x) - 1; }
CRT double exp2(double x) { return exp(x * 0.69314718055994530942); }
CRT double pow(double x, double y)
{
    if (y == 0)
        return 1;
    if (x != x || y != y)
        return __builtin_nan("");
    if (y == __builtin_trunc(y) && __builtin_fabs(y) < 1e9) {
        long long n = (long long)y;
        BOOL neg = n < 0;
        if (neg)
            n = -n;
        double r = 1, b = x;
        while (n) {
            if (n & 1)
                r *= b;
            b *= b;
            n >>= 1;
        }
        return neg ? 1 / r : r;
    }
    if (x < 0)
        return __builtin_nan("");
    if (x == 0)
        return y > 0 ? 0 : __builtin_inf();
    return exp(y * log(x));
}
CRT double cbrt(double x)
{
    if (x == 0)
        return x;
    double r = x < 0 ? -pow(-x, 1.0 / 3) : pow(x, 1.0 / 3);
    return r - (r * r * r - x) / (3 * r * r);
}
CRT double hypot(double a, double b) { return __builtin_sqrt(a * a + b * b); }
CRT double _hypot(double a, double b) { return hypot(a, b); }

/* sine and cosine near 0, |x| <= pi/4 */
static double ksin(double x)
{
    double x2 = x * x;
    return x * (1 + x2 * (-1.0 / 6 + x2 * (1.0 / 120 + x2 * (-1.0 / 5040 + x2 * (1.0 / 362880 + x2 * (-1.0 / 39916800 + x2 * (1.0 / 6227020800.0)))))));
}
static double kcos(double x)
{
    double x2 = x * x;
    return 1 + x2 * (-0.5 + x2 * (1.0 / 24 + x2 * (-1.0 / 720 + x2 * (1.0 / 40320 + x2 * (-1.0 / 3628800 + x2 * (1.0 / 479001600.0))))));
}
static double reduce(double x, int *q)
{
    double k = __builtin_round(x / (PI / 2));
    *q = (int)((long long)k & 3);
    return x - k * 1.57079632673412561417 - k * 6.07710050650619224932e-11;
}
CRT double sin(double x)
{
    if (!_finite(x))
        return __builtin_nan("");
    int q;
    double r = reduce(x, &q);
    switch (q) {
    case 0: return ksin(r);
    case 1: return kcos(r);
    case 2: return -ksin(r);
    default: return -kcos(r);
    }
}
CRT double cos(double x)
{
    if (!_finite(x))
        return __builtin_nan("");
    int q;
    double r = reduce(x, &q);
    switch (q) {
    case 0: return kcos(r);
    case 1: return -ksin(r);
    case 2: return -kcos(r);
    default: return ksin(r);
    }
}
CRT double tan(double x) { return sin(x) / cos(x); }
CRT double atan(double x)
{
    if (x != x)
        return x;
    BOOL neg = x < 0, inv = FALSE, shift = FALSE;
    if (neg)
        x = -x;
    if (x > 1) {
        x = 1 / x;
        inv = TRUE;
    }
    if (x > 0.26794919243112270647) {       /* tan(pi/12) */
        x = (x * 1.73205080756887729353 - 1) / (1.73205080756887729353 + x);
        shift = TRUE;
    }
    double x2 = x * x, t = x, s = 0;
    for (int i = 1; i < 40; i += 2) {
        s += (i & 2 ? -t : t) / i;
        t *= x2;
    }
    if (shift)
        s += PI / 6;
    if (inv)
        s = PI / 2 - s;
    return neg ? -s : s;
}
CRT double atan2(double y, double x)
{
    if (x > 0) return atan(y / x);
    if (x < 0) return y >= 0 ? atan(y / x) + PI : atan(y / x) - PI;
    return y > 0 ? PI / 2 : y < 0 ? -PI / 2 : 0;
}
CRT double asin(double x) { return x < -1 || x > 1 ? __builtin_nan("") : atan2(x, __builtin_sqrt(1 - x * x)); }
CRT double acos(double x) { return x < -1 || x > 1 ? __builtin_nan("") : atan2(__builtin_sqrt(1 - x * x), x); }
CRT double sinh(double x) { double e = exp(x); return (e - 1 / e) / 2; }
CRT double cosh(double x) { double e = exp(x); return (e + 1 / e) / 2; }
CRT double tanh(double x)
{
    if (x > 20) return 1;
    if (x < -20) return -1;
    double e = exp(2 * x);
    return (e - 1) / (e + 1);
}
CRT double asinh(double x) { return log(x + __builtin_sqrt(x * x + 1)); }
CRT double acosh(double x) { return log(x + __builtin_sqrt(x * x - 1)); }
CRT double atanh(double x) { return 0.5 * log((1 + x) / (1 - x)); }
CRT double _logb(double x) { int e; frexp(x, &e); return e - 1; }

CRT float fabsf(float v) { return __builtin_fabsf(v); }
CRT float sqrtf(float v) { return __builtin_sqrtf(v); }
CRT float floorf(float v) { return __builtin_floorf(v); }
CRT float ceilf(float v) { return __builtin_ceilf(v); }
CRT float truncf(float v) { return __builtin_truncf(v); }
CRT float roundf(float v) { return __builtin_roundf(v); }
CRT long lroundf(float v) { return (long)__builtin_roundf(v); }
CRT float sinf(float v) { return (float)sin(v); }
CRT float cosf(float v) { return (float)cos(v); }
CRT float tanf(float v) { return (float)tan(v); }
CRT float asinf(float v) { return (float)asin(v); }
CRT float acosf(float v) { return (float)acos(v); }
CRT float atanf(float v) { return (float)atan(v); }
CRT float atan2f(float a, float b) { return (float)atan2(a, b); }
CRT float expf(float v) { return (float)exp(v); }
CRT float logf(float v) { return (float)log(v); }
CRT float log10f(float v) { return (float)log10(v); }
CRT float log2f(float v) { return (float)log2(v); }
CRT float powf(float a, float b) { return (float)pow(a, b); }
CRT float fmodf(float a, float b) { return (float)fmod(a, b); }
CRT float sinhf(float v) { return (float)sinh(v); }
CRT float coshf(float v) { return (float)cosh(v); }
CRT float tanhf(float v) { return (float)tanh(v); }
CRT float hypotf(float a, float b) { return (float)hypot(a, b); }
CRT float ldexpf(float v, int e) { return (float)ldexp(v, e); }
CRT float frexpf(float v, int *e) { return (float)frexp(v, e); }
CRT float modff(float v, float *ip) { double i; float r = (float)modf(v, &i); *ip = (float)i; return r; }
CRT float cbrtf(float v) { return (float)cbrt(v); }
CRT float fminf(float a, float b) { return a < b ? a : b; }
CRT float fmaxf(float a, float b) { return a > b ? a : b; }
CRT float copysignf(float a, float b) { return __builtin_copysignf(a, b); }
CRT int _finitef(float v) { return _finite(v); }
CRT int _isnanf(float v) { return v != v; }

typedef struct { int type; char *name; double arg1, arg2, retval; } exception_t;
CRT int _matherr(exception_t *e) { return 0; }

/* ---- time ----------------------------------------------------------------------------------- */

static long long unix_now(void)
{
    FILETIME f;
    GetSystemTimeAsFileTime(&f);
    uint64_t v = f.dwLowDateTime | ((uint64_t)f.dwHighDateTime << 32);
    return (long long)(v / 10000000ULL) - 11644473600LL;
}
CRT time64_t _time64(time64_t *t) { time64_t v = unix_now(); if (t) *t = v; return v; }
CRT long _time32(long *t) { long v = (long)unix_now(); if (t) *t = v; return v; }
CRT time64_t time(time64_t *t) { return _time64(t); }
CRT long clock(void) { static uint32_t start; uint32_t n = GetTickCount(); if (!start) start = n; return (long)(n - start); }
CRT double _difftime64(time64_t a, time64_t b) { return (double)(a - b); }
CRT double difftime(time64_t a, time64_t b) { return (double)(a - b); }

static struct tm tm_buf;
static void to_tm(long long t, struct tm *out)
{
    long long days = t / 86400;
    int rem = (int)(t % 86400);
    if (rem < 0)
        rem += 86400, days--;
    out->tm_hour = rem / 3600;
    out->tm_min = rem / 60 % 60;
    out->tm_sec = rem % 60;
    out->tm_wday = (int)((days + 4) % 7);
    if (out->tm_wday < 0)
        out->tm_wday += 7;
    long long z = days + 719468, era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = (unsigned)(z - era * 146097);
    unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int y = (int)(yoe + era * 400);
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    unsigned mp = (5 * doy + 2) / 153;
    int d = (int)(doy - (153 * mp + 2) / 5 + 1), m = (int)(mp < 10 ? mp + 3 : mp - 9);
    y += m <= 2;
    out->tm_year = y - 1900;
    out->tm_mon = m - 1;
    out->tm_mday = d;
    static const int cum[] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    BOOL leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    out->tm_yday = cum[m - 1] + d - 1 + (leap && m > 2);
    out->tm_isdst = 0;
}
CRT struct tm *_localtime64(const time64_t *t) { to_tm(*t, &tm_buf); return &tm_buf; }
CRT struct tm *_gmtime64(const time64_t *t) { to_tm(*t, &tm_buf); return &tm_buf; }
CRT struct tm *localtime(const time64_t *t) { return _localtime64(t); }
CRT struct tm *gmtime(const time64_t *t) { return _gmtime64(t); }
CRT struct tm *_localtime32(const long *t) { to_tm(*t, &tm_buf); return &tm_buf; }
CRT struct tm *_gmtime32(const long *t) { to_tm(*t, &tm_buf); return &tm_buf; }
CRT int _localtime64_s(struct tm *o, const time64_t *t) { to_tm(*t, o); return 0; }
CRT int _gmtime64_s(struct tm *o, const time64_t *t) { to_tm(*t, o); return 0; }
CRT int _localtime32_s(struct tm *o, const long *t) { to_tm(*t, o); return 0; }
CRT int _gmtime32_s(struct tm *o, const long *t) { to_tm(*t, o); return 0; }
CRT time64_t _mktime64(struct tm *tm)
{
    int y = tm->tm_year + 1900, m = tm->tm_mon + 1;
    y += (m - 1) / 12;
    m = (m - 1) % 12 + 1;
    if (m <= 0)
        m += 12, y--;
    int yy = y - (m <= 2);
    long long era = (yy >= 0 ? yy : yy - 399) / 400;
    unsigned yoe = (unsigned)(yy - era * 400);
    unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + tm->tm_mday - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    long long days = era * 146097 + doe - 719468;
    time64_t t = days * 86400 + tm->tm_hour * 3600 + tm->tm_min * 60 + tm->tm_sec;
    to_tm(t, tm);
    return t;
}
CRT time64_t mktime(struct tm *tm) { return _mktime64(tm); }
CRT long _mktime32(struct tm *tm) { return (long)_mktime64(tm); }
CRT time64_t _mkgmtime64(struct tm *tm) { return _mktime64(tm); }

static const char *const wday_names[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
static const char *const mon_names[] = { "January", "February", "March", "April", "May", "June", "July", "August",
                                         "September", "October", "November", "December" };
CRT size_t strftime(char *out, size_t n, const char *fmt, const struct tm *t)
{
    size_t o = 0;
    char tmp[64];
    for (; *fmt && o + 1 < n; fmt++) {
        if (*fmt != '%') {
            out[o++] = *fmt;
            continue;
        }
        fmt++;
        if (*fmt == '#')
            fmt++;
        tmp[0] = 0;
        switch (*fmt) {
        case 'a': w_snprintf(tmp, sizeof tmp, "%.3s", wday_names[t->tm_wday % 7]); break;
        case 'A': w_snprintf(tmp, sizeof tmp, "%s", wday_names[t->tm_wday % 7]); break;
        case 'b': case 'h': w_snprintf(tmp, sizeof tmp, "%.3s", mon_names[t->tm_mon % 12]); break;
        case 'B': w_snprintf(tmp, sizeof tmp, "%s", mon_names[t->tm_mon % 12]); break;
        case 'c': w_snprintf(tmp, sizeof tmp, "%02d/%02d/%02d %02d:%02d:%02d", t->tm_mon + 1, t->tm_mday, t->tm_year % 100,
                             t->tm_hour, t->tm_min, t->tm_sec); break;
        case 'd': w_snprintf(tmp, sizeof tmp, "%02d", t->tm_mday); break;
        case 'e': w_snprintf(tmp, sizeof tmp, "%2d", t->tm_mday); break;
        case 'H': w_snprintf(tmp, sizeof tmp, "%02d", t->tm_hour); break;
        case 'I': w_snprintf(tmp, sizeof tmp, "%02d", t->tm_hour % 12 ? t->tm_hour % 12 : 12); break;
        case 'j': w_snprintf(tmp, sizeof tmp, "%03d", t->tm_yday + 1); break;
        case 'm': w_snprintf(tmp, sizeof tmp, "%02d", t->tm_mon + 1); break;
        case 'M': w_snprintf(tmp, sizeof tmp, "%02d", t->tm_min); break;
        case 'p': w_snprintf(tmp, sizeof tmp, "%s", t->tm_hour < 12 ? "AM" : "PM"); break;
        case 'S': w_snprintf(tmp, sizeof tmp, "%02d", t->tm_sec); break;
        case 'w': w_snprintf(tmp, sizeof tmp, "%d", t->tm_wday); break;
        case 'x': case 'D': w_snprintf(tmp, sizeof tmp, "%02d/%02d/%02d", t->tm_mon + 1, t->tm_mday, t->tm_year % 100); break;
        case 'X': case 'T': w_snprintf(tmp, sizeof tmp, "%02d:%02d:%02d", t->tm_hour, t->tm_min, t->tm_sec); break;
        case 'R': w_snprintf(tmp, sizeof tmp, "%02d:%02d", t->tm_hour, t->tm_min); break;
        case 'F': w_snprintf(tmp, sizeof tmp, "%d-%02d-%02d", t->tm_year + 1900, t->tm_mon + 1, t->tm_mday); break;
        case 'y': w_snprintf(tmp, sizeof tmp, "%02d", t->tm_year % 100); break;
        case 'Y': w_snprintf(tmp, sizeof tmp, "%d", t->tm_year + 1900); break;
        case 'z': case 'Z': break;
        case 'n': tmp[0] = '\n', tmp[1] = 0; break;
        case 't': tmp[0] = '\t', tmp[1] = 0; break;
        case '%': tmp[0] = '%', tmp[1] = 0; break;
        }
        for (char *p = tmp; *p && o + 1 < n; p++)
            out[o++] = *p;
    }
    out[o] = 0;
    return *fmt ? 0 : o;
}
CRT size_t _Strftime(char *out, size_t n, const char *fmt, const struct tm *t, void *x) { return strftime(out, n, fmt, t); }
CRT size_t wcsftime(wchar_t *out, size_t n, const wchar_t *fmt, const struct tm *t)
{
    char f[256], o[512];
    w_to_utf8(fmt, -1, f, sizeof f);
    size_t k = strftime(o, sizeof o, f, t);
    w_from_utf8(o, (int)k, out, (int)n);
    return k;
}
CRT char *asctime(const struct tm *t)
{
    static char b[32];
    w_snprintf(b, sizeof b, "%.3s %.3s %2d %02d:%02d:%02d %d\n", wday_names[t->tm_wday % 7], mon_names[t->tm_mon % 12],
               t->tm_mday, t->tm_hour, t->tm_min, t->tm_sec, t->tm_year + 1900);
    return b;
}
CRT char *_ctime64(const time64_t *t) { return asctime(_localtime64(t)); }
CRT char *ctime(const time64_t *t) { return _ctime64(t); }
CRT int asctime_s(char *b, size_t n, const struct tm *t) { w_strncpy0(b, asctime(t), n); return 0; }
CRT int _ctime64_s(char *b, size_t n, const time64_t *t) { w_strncpy0(b, _ctime64(t), n); return 0; }
CRT void _tzset(void) { }
CRT int _daylight;
CRT long _timezone;
CRT char *_tzname[2] = { (char *)"Local", (char *)"Local" };
CRT int *__daylight(void) { return &_daylight; }
CRT long *__timezone(void) { return &_timezone; }
CRT char **__tzname(void) { return _tzname; }
CRT int _get_timezone(long *t) { *t = 0; return 0; }
CRT int _get_daylight(int *d) { *d = 0; return 0; }
CRT int _get_dstbias(long *d) { *d = 0; return 0; }
struct _timeb { long long time; unsigned short millitm; short timezone, dstflag; };
CRT void _ftime64(struct _timeb *t) { t->time = unix_now(); t->millitm = (unsigned short)(GetTickCount() % 1000); t->timezone = 0; t->dstflag = 0; }
CRT void _ftime(struct _timeb *t) { _ftime64(t); }
CRT int _ftime64_s(struct _timeb *t) { _ftime64(t); return 0; }
CRT int timespec_get(void *ts, int base)
{
    long long *p = ts;
    p[0] = unix_now();
    ((long *)(p + 1))[0] = (long)(GetTickCount() % 1000) * 1000000;
    return base;
}
CRT int _timespec64_get(void *ts, int base) { return timespec_get(ts, base); }
CRT void _sleep(unsigned long ms) { Sleep(ms); }

/* threads, through kernel32 */
CRT uintptr_t _beginthreadex(void *sec, unsigned stack, void *fn, void *arg, unsigned flags, unsigned *id)
{
    DWORD tid;
    HANDLE h = CreateThread(sec, stack, (LPTHREAD_START_ROUTINE)fn, arg, flags, &tid);
    if (!h) {
        err_no = 11;                        /* EAGAIN */
        return 0;
    }
    if (id)
        *id = tid;
    return (uintptr_t)h;
}
CRT uintptr_t _beginthread(void *fn, unsigned stack, void *arg)
{
    /* a void function: its result is ignored, which the calling convention allows */
    uintptr_t h = _beginthreadex(NULL, stack, fn, arg, 0, NULL);
    if (!h)
        return (uintptr_t)-1;
    CloseHandle((HANDLE)h);
    return h;
}
CRT void _endthreadex(unsigned code) { ExitThread(code); }
CRT void _endthread(void) { ExitThread(0); }
CRT int _getpid(void) { return (int)GetCurrentProcessId(); }
CRT unsigned long __threadid(void) { return GetCurrentThreadId(); }
CRT uintptr_t __threadhandle(void) { return (uintptr_t)GetCurrentThread(); }
CRT void _Init_thread_header(int *p) { }
CRT void _Init_thread_footer(int *p) { }
CRT void _Init_thread_abort(int *p) { }
CRT int _Init_thread_epoch;
CRT int _tls_index;
