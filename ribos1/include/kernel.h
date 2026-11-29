/* RibOS - core kernel definitions shared by every architecture. */
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>
#include "arch.h"      /* arch/<arch>/include/arch.h */

#define RIBOS_NAME    "RibOS"
#define RIBOS_VERSION "10"

#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))
#define ABS_DIFF(a, b) ((a) > (b) ? (a) - (b) : (b) - (a))
#define ALIGN_UP(v, a) (((v) + ((a) - 1)) & ~((uintptr_t)(a) - 1))

/* ---- library (lib/) ------------------------------------------------------ */
void  *memcpy(void *dst, const void *src, size_t n);
void  *memmove(void *dst, const void *src, size_t n);
void  *memset(void *dst, int c, size_t n);
int    memcmp(const void *a, const void *b, size_t n);
void  *memchr(const void *s, int c, size_t n);
void   memset32(uint32_t *dst, uint32_t v, size_t count);
size_t strlen(const char *s);
char  *strcpy(char *dst, const char *src);
char  *strncpy(char *dst, const char *src, size_t n);
size_t strlcpy(char *dst, const char *src, size_t size);
size_t strlcat(char *dst, const char *src, size_t size);
char  *strcat(char *dst, const char *src);
int    strcmp(const char *a, const char *b);
int    strncmp(const char *a, const char *b, size_t n);
int    strcasecmp(const char *a, const char *b);
int    strncasecmp(const char *a, const char *b, size_t n);
char  *strchr(const char *s, int c);
char  *strrchr(const char *s, int c);
char  *strstr(const char *h, const char *n);
int    toupper(int c);
int    tolower(int c);
int    isdigit(int c);
int    isalpha(int c);
int    isalnum(int c);
int    isspace(int c);
int    isprint(int c);
long   strtol(const char *s, const char **end, int base);
int    atoi(const char *s);

int  kvsnprintf(char *buf, size_t size, const char *fmt, va_list ap);
int  ksnprintf(char *buf, size_t size, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
void kprintf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));  /* serial log */
void panic(const char *fmt, ...) __attribute__((noreturn, format(printf, 1, 2)));

uint32_t rand32(void);
void     random_add(const void *data, size_t n);     /* stir events into the key pool */
void     random_bytes(void *out, size_t n);          /* for keys (lib/random.c) */
void     srand32(uint32_t seed);

/* the little floating point maths the apps need (lib/math.c) */
double k_sin(double x);
double k_cos(double x);
double k_sqrt(double x);
double k_fabs(double x);
#define K_PI 3.14159265358979323846

/* ---- memory (kernel/mm.c) -------------------------------------------------- */
void  mm_init(uintptr_t start, uintptr_t end);
void *kmalloc(size_t size);
void *kzalloc(size_t size);
void *krealloc(void *p, size_t size);
void  kfree(void *p);
void *kmalloc_aligned(size_t size, size_t align);   /* never freed */
void  mm_stats(size_t *heap_total, size_t *heap_used, uint32_t *blocks);
char *kstrdup(const char *s);

/* ---- boot information (filled in by arch_start) --------------------------- */
typedef struct boot_info {
    uint32_t  mem_kb;                /* usable RAM */
    uintptr_t heap_start, heap_end;
    char      cmdline[128];
    char      loader[48];            /* who started us */
    char      machine[64];           /* e.g. "QEMU virt" or "PC" */
    bool      safe_mode;             /* "safe" on the command line: 640x480 */
    int       boot_media;            /* BOOT_CD, BOOT_DISK or 0 when not known */
} boot_info_t;
#define BOOT_CD   1
#define BOOT_DISK 2
extern boot_info_t boot_info;

void kmain(void) __attribute__((noreturn));   /* architecture independent start */

/* ---- architecture services (arch/<arch>/) ----------------------------------- */
void        timer_init(uint32_t hz);
uint32_t    timer_ms(void);
void        timer_sleep(uint32_t ms);
uint64_t    arch_cycles(void);                  /* free running counter for seeding */
void        arch_cpu_describe(char *buf, size_t n);
const char *arch_name(void);

/* ---- several processors (arch/<arch>/smp.c) -----------------------------------
 * Extra processors run programs side by side. The kernel itself runs on one
 * processor at a time: whichever one enters it takes the kernel lock, and the
 * first processor holds it whenever it is not idle. */
#define MAX_CPUS 8
int         cpu_id(void);                       /* 0 is the processor that started RibOS */
int         cpu_count(void);                    /* processors running */
void        smp_start(void);                    /* start the others (once the kernel is set up) */
void        kernel_lock(void);
void        kernel_unlock(void);
void        kernel_yield(void);                 /* let another processor in, if one is waiting */
void        cpu_idle(void);                     /* interrupts masked: wait for one, without the lock */
void        smp_kick(void);                     /* wake idle processors: there is a program to run */
