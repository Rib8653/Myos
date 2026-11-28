/* RibOS - kernel-mode drivers (.sys files), see kernel/ntos.c. */
#pragma once
#include "kernel.h"

typedef struct { const char *name; void *fn; } ntos_export_t;

/* what the platform adds to the kernel's exports (drivers/<platform>/ntos_*.c) */
extern const ntos_export_t ntos_arch_exports[];
extern const int ntos_arch_export_count;

void ntos_load_drivers(void);       /* every .sys in C:\Windows\System32\drivers */
int  ntos_driver_count(void);
int  ntos_running_count(void);
void ntos_driver_info(int i, const char **file, const char **description, const char **status, uint64_t *base,
                      uint32_t *size);
