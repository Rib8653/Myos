/* RibOS - the C library's stdio, as msvcrt.dll has it (see windows.h) */
#pragma once
#include <stddef.h>
#include <stdarg.h>
#define _CRTIMP __declspec(dllimport)
typedef struct _iobuf { char *_ptr; int _cnt; char *_base; int _flag, _file, _charbuf, _bufsiz; char *_tmpfname; } FILE;
_CRTIMP FILE *__acrt_iob_func(unsigned i);
#define stdin  (__acrt_iob_func(0))
#define stdout (__acrt_iob_func(1))
#define stderr (__acrt_iob_func(2))
#define EOF (-1)
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
_CRTIMP int printf(const char *fmt, ...);
_CRTIMP int fprintf(FILE *f, const char *fmt, ...);
_CRTIMP int sprintf(char *buf, const char *fmt, ...);
_CRTIMP int snprintf(char *buf, size_t n, const char *fmt, ...);
_CRTIMP int vprintf(const char *fmt, va_list ap);
_CRTIMP int vfprintf(FILE *f, const char *fmt, va_list ap);
_CRTIMP int vsnprintf(char *buf, size_t n, const char *fmt, va_list ap);
_CRTIMP int scanf(const char *fmt, ...);
_CRTIMP int sscanf(const char *s, const char *fmt, ...);
_CRTIMP int fscanf(FILE *f, const char *fmt, ...);
_CRTIMP int puts(const char *s);
_CRTIMP int putchar(int c);
_CRTIMP int getchar(void);
_CRTIMP int fputs(const char *s, FILE *f);
_CRTIMP int fputc(int c, FILE *f);
_CRTIMP int fgetc(FILE *f);
_CRTIMP char *fgets(char *buf, int n, FILE *f);
_CRTIMP FILE *fopen(const char *path, const char *mode);
_CRTIMP int fclose(FILE *f);
_CRTIMP size_t fread(void *p, size_t size, size_t n, FILE *f);
_CRTIMP size_t fwrite(const void *p, size_t size, size_t n, FILE *f);
_CRTIMP int fflush(FILE *f);
_CRTIMP int fseek(FILE *f, long off, int how);
_CRTIMP long ftell(FILE *f);
_CRTIMP int feof(FILE *f);
_CRTIMP int remove(const char *path);
