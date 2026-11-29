/* RibOS - the C library's string functions, as msvcrt.dll has them */
#pragma once
#include <stddef.h>
#define _CRTIMP __declspec(dllimport)
_CRTIMP void *memcpy(void *d, const void *s, size_t n);
_CRTIMP void *memmove(void *d, const void *s, size_t n);
_CRTIMP void *memset(void *d, int c, size_t n);
_CRTIMP int memcmp(const void *a, const void *b, size_t n);
_CRTIMP size_t strlen(const char *s);
_CRTIMP char *strcpy(char *d, const char *s);
_CRTIMP char *strncpy(char *d, const char *s, size_t n);
_CRTIMP char *strcat(char *d, const char *s);
_CRTIMP int strcmp(const char *a, const char *b);
_CRTIMP int strncmp(const char *a, const char *b, size_t n);
_CRTIMP int _stricmp(const char *a, const char *b);
_CRTIMP int _strnicmp(const char *a, const char *b, size_t n);
_CRTIMP char *strchr(const char *s, int c);
_CRTIMP char *strrchr(const char *s, int c);
_CRTIMP char *strstr(const char *h, const char *n);
_CRTIMP size_t strspn(const char *s, const char *set);
_CRTIMP size_t strcspn(const char *s, const char *set);
_CRTIMP char *strtok(char *s, const char *delim);
