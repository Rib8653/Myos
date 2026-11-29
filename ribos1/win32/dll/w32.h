/* RibOS - what RibOS's Windows DLLs share inside (not for programs).
 * Each DLL is built with w32lib.c linked in privately. */
#pragma once
#define RIB_BUILDING_DLL 1
/* the DLL being built exports what windows.h declares for it */
#if defined(RIB_DLL_KERNEL32)
#define WINBASEAPI __declspec(dllexport)
#elif defined(RIB_DLL_USER32)
#define WINUSERAPI __declspec(dllexport)
#elif defined(RIB_DLL_GDI32)
#define WINGDIAPI __declspec(dllexport)
#elif defined(RIB_DLL_ADVAPI32)
#define WINADVAPI __declspec(dllexport)
#endif
#include <stdbool.h>
#include <windows.h>
#include "abi.h"

#define EXPORT __declspec(dllexport)

/* ---- system calls ---------------------------------------------------------- */
typedef long long sl_t;                  /* "long" is 32 bits on Windows */
static inline sl_t rib_sys(sl_t nr, sl_t a, sl_t b, sl_t c, sl_t d, sl_t e, sl_t f)
{
    register sl_t x0 __asm__("x0") = a;
    register sl_t x1 __asm__("x1") = b;
    register sl_t x2 __asm__("x2") = c;
    register sl_t x3 __asm__("x3") = d;
    register sl_t x4 __asm__("x4") = e;
    register sl_t x5 __asm__("x5") = f;
    register sl_t x8 __asm__("x8") = nr;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5), "r"(x8) : "memory");
    return x0;
}
#define SYS0(n) rib_sys(n, 0, 0, 0, 0, 0, 0)
#define SYS1(n, a) rib_sys(n, (sl_t)(a), 0, 0, 0, 0, 0)
#define SYS2(n, a, b) rib_sys(n, (sl_t)(a), (sl_t)(b), 0, 0, 0, 0)
#define SYS3(n, a, b, c) rib_sys(n, (sl_t)(a), (sl_t)(b), (sl_t)(c), 0, 0, 0)
#define SYS4(n, a, b, c, d) rib_sys(n, (sl_t)(a), (sl_t)(b), (sl_t)(c), (sl_t)(d), 0, 0)
#define SYS5(n, a, b, c, d, e) rib_sys(n, (sl_t)(a), (sl_t)(b), (sl_t)(c), (sl_t)(d), (sl_t)(e), 0)
#define SYS6(n, a, b, c, d, e, f) rib_sys(n, (sl_t)(a), (sl_t)(b), (sl_t)(c), (sl_t)(d), (sl_t)(e), (sl_t)(f))

/* ---- w32lib.c: private helpers ---------------------------------------------- */
void  *w_memcpy(void *d, const void *s, size_t n);
void  *w_memset(void *d, int c, size_t n);
int    w_strlen(const char *s);
int    w_wcslen(const WCHAR *s);
char  *w_strncpy0(char *d, const char *s, size_t n);      /* always ends with 0 */
int    w_stricmp(const char *a, const char *b);
int    w_toupper(int c);
int    w_tolower(int c);
/* UTF-16 to and from UTF-8; n counts code units, -1 to the end; results end with 0 */
int    w_to_utf8(const WCHAR *s, int n, char *out, int max);
int    w_from_utf8(const char *s, int n, WCHAR *out, int max);
/* printf: out(ctx, text, len) gets the pieces; returns the length */
typedef void (*w_out_t)(void *ctx, const char *s, int n);
int    w_format(w_out_t out, void *ctx, const char *fmt, va_list ap, int wide_fmt);
int    w_vsnprintf(char *buf, size_t n, const char *fmt, va_list ap);
int    w_snprintf(char *buf, size_t n, const char *fmt, ...);
