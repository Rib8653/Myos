/* RibOS - the C library's stdlib, as msvcrt.dll has it */
#pragma once
#include <stddef.h>
#define _CRTIMP __declspec(dllimport)
#define RAND_MAX 0x7FFF
#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
_CRTIMP void *malloc(size_t n);
_CRTIMP void *calloc(size_t c, size_t n);
_CRTIMP void *realloc(void *p, size_t n);
_CRTIMP void free(void *p);
_CRTIMP int atoi(const char *s);
_CRTIMP double atof(const char *s);
_CRTIMP long strtol(const char *s, char **end, int base);
_CRTIMP unsigned long strtoul(const char *s, char **end, int base);
_CRTIMP long long strtoll(const char *s, char **end, int base);
_CRTIMP unsigned long long strtoull(const char *s, char **end, int base);
_CRTIMP double strtod(const char *s, char **end);
_CRTIMP int rand(void);
_CRTIMP void srand(unsigned seed);
_CRTIMP int abs(int v);
_CRTIMP void qsort(void *base, size_t n, size_t size, int (*cmp)(const void *, const void *));
_CRTIMP void exit(int code) __attribute__((noreturn));
_CRTIMP char *getenv(const char *name);
