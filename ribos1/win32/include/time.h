/* RibOS - the C library's time functions, as msvcrt.dll has them */
#pragma once
#include <stddef.h>
#define _CRTIMP __declspec(dllimport)
typedef long long time_t;
struct tm { int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst; };
_CRTIMP time_t time(time_t *t);
_CRTIMP struct tm *localtime(const time_t *t);
_CRTIMP size_t strftime(char *out, size_t n, const char *fmt, const struct tm *t);
