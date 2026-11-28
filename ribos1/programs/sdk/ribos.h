/* RibOS SDK: everything a RibOS program can use.
 *
 * Programs are written in C and built with the RibOS Makefile (see
 * programs/README.md). They get a small C library (strings, printf, malloc),
 * the console, files, the clock, and windows they draw into. */
#pragma once
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "abi.h"

/* ---- the kernel ----------------------------------------------------------- */
long syscall6(long nr, long a, long b, long c, long d, long e, long f);
#define syscall0(n) syscall6(n, 0, 0, 0, 0, 0, 0)
#define syscall1(n, a) syscall6(n, (long)(a), 0, 0, 0, 0, 0)
#define syscall2(n, a, b) syscall6(n, (long)(a), (long)(b), 0, 0, 0, 0)
#define syscall3(n, a, b, c) syscall6(n, (long)(a), (long)(b), (long)(c), 0, 0, 0)
#define syscall4(n, a, b, c, d) syscall6(n, (long)(a), (long)(b), (long)(c), (long)(d), 0, 0)

void     exit(int code) __attribute__((noreturn));
int      write(int fd, const void *buf, int len);
int      read(int fd, void *buf, int max);
unsigned time_ms(void);                     /* milliseconds since RibOS started */
void     sleep_ms(unsigned ms);
void     local_time(ribos_time_t *t);
unsigned random32(void);
void    *sbrk(long bytes);

/* ---- C library ------------------------------------------------------------- */
void  *memcpy(void *d, const void *s, size_t n);
void  *memmove(void *d, const void *s, size_t n);
void  *memset(void *d, int c, size_t n);
int    memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
int    strcmp(const char *a, const char *b);
int    strncmp(const char *a, const char *b, size_t n);
char  *strcpy(char *d, const char *s);
char  *strncpy(char *d, const char *s, size_t n);
char  *strcat(char *d, const char *s);
char  *strchr(const char *s, int c);
char  *strrchr(const char *s, int c);
int    atoi(const char *s);
int    abs(int v);
int    toupper(int c);
int    tolower(int c);
int    isdigit(int c);
int    isalpha(int c);
int    isspace(int c);

int    printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
int    snprintf(char *buf, size_t n, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
int    vsnprintf(char *buf, size_t n, const char *fmt, va_list ap);
int    puts(const char *s);                 /* with a newline */
int    putchar(int c);
char  *read_line(char *buf, int max);       /* a line typed in the console, no newline */

void  *malloc(size_t n);
void  *calloc(size_t count, size_t n);
void  *realloc(void *p, size_t n);
void   free(void *p);

/* ---- files: paths like "Documents/notes.txt" or "C:\Documents\notes.txt" --- */
long   file_read(const char *path, void *buf, long max);   /* bytes, or -1 */
int    file_write(const char *path, const void *buf, long len);
long   file_size(const char *path);         /* -1 missing, -2 a folder */
int    file_delete(const char *path);       /* sends it to the Trash */
long   list_dir(const char *path, char *buf, long max);    /* one name per line */

/* ---- the desktop ------------------------------------------------------------ */
void   message_box(const char *title, const char *text);
int    run(const char *program, const char *argument);

typedef struct {
    int id, width, height;
    uint32_t *pixels;                       /* width * height, 0xRRGGBB */
} window;

window *window_open(const char *title, int width, int height);
void    window_show(window *w);             /* put what you drew on the screen */
void    window_close(window *w);
void    window_title(window *w, const char *title);
/* the next event; timeout in ms, -1 waits for ever; 0 when the time ran out */
int     wait_event(ribos_event_t *e, int timeout_ms);
int     poll_event(ribos_event_t *e);

#define RGB(r, g, b) (((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))
#define BLACK  0x000000
#define WHITE  0xFFFFFF
#define RED    0xE03030
#define GREEN  0x30A030
#define BLUE   0x3060E0
#define YELLOW 0xF0D020
#define GRAY   0x808080
#define SILVER 0xC0C0C0

void put_pixel(window *w, int x, int y, uint32_t c);
void fill_rect(window *w, int x, int y, int width, int height, uint32_t c);
void draw_rect(window *w, int x, int y, int width, int height, uint32_t c);
void draw_line(window *w, int x0, int y0, int x1, int y1, uint32_t c);
void fill_circle(window *w, int cx, int cy, int r, uint32_t c);
void draw_circle(window *w, int cx, int cy, int r, uint32_t c);
int  draw_text(window *w, int x, int y, const char *s, uint32_t c);   /* 8x16 characters */
int  text_width(const char *s);
