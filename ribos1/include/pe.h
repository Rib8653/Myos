/* RibOS - loading Windows programs (kernel/pe.c). */
#pragma once
#include "kernel.h"

#define PE_SYSTEM_DIR  "Windows/System32"
#define PE_EXTRA_BYTES (256u * 1024)      /* start block, TEB, PEB, TLS and stubs */

/* what kind of PE file */
enum { PE_DOS, PE_ARM64, PE_X64, PE_X86, PE_OTHER, PE_DLL, PE_DAMAGED };
int pe_check(const uint8_t *data, size_t size);

typedef struct pe_plan pe_plan_t;
pe_plan_t *pe_plan(const char *path, char *err, size_t errn);
size_t     pe_plan_size(pe_plan_t *pl);          /* bytes of the program's memory it takes */
uint32_t   pe_plan_stack(pe_plan_t *pl);
bool       pe_plan_gui(pe_plan_t *pl);
size_t     pe_plan_x64(pe_plan_t *pl);           /* bytes of x64 code at the start, or 0 */
void       pe_plan_free(pe_plan_t *pl);

typedef struct {
    uint64_t entry, start, teb, images_end;
    uint64_t x64_size, x64_enter;               /* x64 programs: see win32/dll/ribx64.c */
    char **missing;                              /* "dll!function" for each stub */
    int nmissing;
} pe_result_t;
/* load into mem (the program sees it at va); stack_top is the top of its stack */
bool pe_load(pe_plan_t *pl, uint8_t *mem, uint64_t va, size_t size, const char *args, uint32_t pid,
             uint64_t stack_top, pe_result_t *out, char *err, size_t errn);
void pe_free_missing(char **names, int n);
