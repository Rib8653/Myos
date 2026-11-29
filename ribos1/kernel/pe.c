/* RibOS - loading Windows programs (PE files).
 *
 * A Windows program is a PE ("portable executable") file: headers, sections
 * of code and data, a list of the DLL functions it imports, and relocations
 * that let it run at an address other than the one it was linked for. RibOS
 * runs Windows programs made for ARM64 (the processor of Apple silicon
 * Macs): the code runs directly, in user mode, like a RibOS program.
 *
 * The DLLs a program imports (kernel32.dll, user32.dll, gdi32.dll,
 * msvcrt.dll, ...) are RibOS's own, in C:\Windows\System32 (see win32/):
 * they are ordinary ARM64 DLLs that do their work with RibOS system calls.
 * The loader puts the program and its DLLs one after another at the start
 * of the program's memory, applies their relocations, fills in their import
 * tables, and sets up the per-thread and per-process blocks (TEB and PEB)
 * Windows code expects. A function no DLL has is pointed at a small stub
 * that reports it (SYS_W32_MISSING), so a program that never calls it still
 * runs. */
#include "pe.h"
#include "abi.h"
#include "fs.h"

#define MACHINE_ARM64   0xAA64
#define MACHINE_ARM64EC 0xA641
#define MACHINE_ARM64X  0xA64E
#define MACHINE_X64     0x8664
#define MACHINE_I386    0x014C
#define MACHINE_ARMNT   0x01C4

#define DIR_EXPORT 0
#define DIR_IMPORT 1
#define DIR_RELOC  5
#define DIR_TLS    9
#define DIR_DELAY  13

static inline uint16_t rd16(const uint8_t *p) { return p[0] | (p[1] << 8); }
static inline uint32_t rd32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static inline uint64_t rd64(const uint8_t *p) { return rd32(p) | ((uint64_t)rd32(p + 4) << 32); }

/* the headers of a PE file: NULL if it is not one */
static const uint8_t *nt_headers(const uint8_t *d, size_t n)
{
    if (n < 0x40 || d[0] != 'M' || d[1] != 'Z')
        return NULL;
    uint32_t off = rd32(d + 0x3C);
    if (off > n - 24 || memcmp(d + off, "PE\0\0", 4))
        return NULL;
    return d + off;
}

int pe_check(const uint8_t *d, size_t n)
{
    const uint8_t *nt = nt_headers(d, n);
    if (!nt)
        return PE_DOS;
    uint16_t machine = rd16(nt + 4), chars = rd16(nt + 22);
    if (chars & 0x2000)
        return PE_DLL;
    if (n >= (size_t)(nt - d) + 24 + 70 && rd16(nt + 24 + 68) == 1)
        return PE_DLL;                  /* subsystem "native": a driver (.sys), not a program */
    switch (machine) {
    case MACHINE_ARM64:
        break;
    case MACHINE_X64:
        if (rd16(nt + 24) != 0x20B || (size_t)(nt - d) + 24 + rd16(nt + 20) > n)
            return PE_DAMAGED;
        return PE_X64;
    case MACHINE_ARM64EC:
    case MACHINE_ARM64X:
        return PE_OTHER;
    case MACHINE_I386:
        return PE_X86;
    default:
        return PE_OTHER;
    }
    if (rd16(nt + 24) != 0x20B || (size_t)(nt - d) + 24 + rd16(nt + 20) > n)
        return PE_DAMAGED;
    return PE_ARM64;
}

/* ---- the plan: which files, where ------------------------------------------------ */

typedef struct {
    file_t *file;
    const uint8_t *nt, *opt, *sect;
    int nsect;
    uint32_t size_of_image;
    uint64_t pref_base;
    uint64_t at;                    /* offset in the program's memory */
    char name[32];
    bool x64;                       /* x64 code, run by ribx64.dll */
} module_t;

struct pe_plan {
    module_t mods[RIBOS_PE_MAX_MODS];
    int nmods;
    char dir[FS_PATH_MAX];          /* the program's folder */
    size_t images;                  /* bytes for all the images */
    size_t x64_size;                /* the x64 ones come first, in this many bytes */
    bool x64;                       /* an x64 program */
    uint32_t stack;
    bool gui;
    /* filled in by pe_load */
    char **missing;
    int nmissing;
};

/* Windows has many names for its C runtime and core DLLs ("API sets");
 * RibOS has one DLL for each family */
static void canonical(const char *in, char *out, size_t n)
{
    char low[64];
    size_t i;
    for (i = 0; in[i] && i < sizeof low - 1; i++)
        low[i] = (in[i] >= 'A' && in[i] <= 'Z') ? in[i] + 32 : in[i];
    low[i] = 0;
    if (!strchr(low, '.') && i + 4 < sizeof low)
        strlcat(low, ".dll", sizeof low);
    if (!strncmp(low, "api-ms-win-crt-", 15) || !strcmp(low, "ucrtbase.dll") || !strncmp(low, "vcruntime", 9) ||
        !strncmp(low, "msvcr", 5) || !strncmp(low, "msvcp", 5))
        strlcpy(out, "msvcrt.dll", n);
    else if (!strncmp(low, "api-ms-win-core-registry", 24) || !strncmp(low, "api-ms-win-security", 19) ||
             !strncmp(low, "api-ms-win-downlevel-advapi32", 29) || !strcmp(low, "cryptbase.dll"))
        strlcpy(out, "advapi32.dll", n);
    else if (!strncmp(low, "api-ms-win-core-", 16) || !strcmp(low, "kernelbase.dll") || !strcmp(low, "ntdll.dll"))
        strlcpy(out, "kernel32.dll", n);
    else
        strlcpy(out, low, n);
}

static int find_module(pe_plan_t *pl, const char *canon)
{
    for (int i = 0; i < pl->nmods; i++)
        if (!strcmp(pl->mods[i].name, canon))
            return i;
    return -1;
}

static file_t *find_dll(pe_plan_t *pl, const char *canon)
{
    char path[FS_PATH_MAX];
    fs_join(pl->dir, canon, path);
    file_t *f = fs_find(path);
    if (!f || f->dir) {
        fs_join(PE_SYSTEM_DIR, canon, path);
        f = fs_find(path);
    }
    return f && !f->dir ? f : NULL;
}

static bool add_module(pe_plan_t *pl, file_t *f, const char *canon, char *err, size_t errn)
{
    if (pl->nmods >= RIBOS_PE_MAX_MODS) {
        ksnprintf(err, errn, "it needs too many DLLs.");
        return false;
    }
    module_t *m = &pl->mods[pl->nmods];
    m->nt = nt_headers(f->data, f->size);
    int kind = m->nt ? pe_check(f->data, f->size) : PE_DOS;
    uint16_t machine = m->nt ? rd16(m->nt + 4) : 0;
    /* an x64 program may bring x64 DLLs of its own; RibOS's are ARM64 */
    bool x64_ok = machine == MACHINE_X64 && (pl->nmods == 0 || pl->x64);
    if (!m->nt || (kind != PE_ARM64 && kind != PE_DLL && kind != PE_X64) ||
        (machine != MACHINE_ARM64 && !x64_ok) || rd16(m->nt + 24) != 0x20B) {
        ksnprintf(err, errn, "%s is not an ARM64 or x64 Windows file.", canon);
        return false;
    }
    m->x64 = machine == MACHINE_X64;
    if (pl->nmods == 0)
        pl->x64 = m->x64;
    m->file = f;
    m->opt = m->nt + 24;
    m->nsect = rd16(m->nt + 6);
    m->sect = m->opt + rd16(m->nt + 20);
    m->size_of_image = rd32(m->opt + 56);
    m->pref_base = rd64(m->opt + 24);
    if ((size_t)(m->sect - f->data) + m->nsect * 40 > f->size || m->size_of_image > (128u << 20) ||
        rd32(m->opt + 60) > f->size) {
        ksnprintf(err, errn, "%s is damaged.", canon);
        return false;
    }
    if (rd16(m->nt + 22) & 1) {                 /* no relocations: it cannot be moved */
        ksnprintf(err, errn, "%s was built to run at one fixed address.", canon);
        return false;
    }
    for (int i = 0; i < m->nsect; i++) {
        const uint8_t *s = m->sect + i * 40;
        uint32_t va = rd32(s + 12), vsize = rd32(s + 8), raw = rd32(s + 16), ptr = rd32(s + 20);
        if ((uint64_t)va + MAX(vsize, raw) > ALIGN_UP((uint64_t)m->size_of_image, 4096) + 4096 ||
            (raw && (uint64_t)ptr + raw > f->size)) {
            ksnprintf(err, errn, "%s is damaged.", canon);
            return false;
        }
    }
    strlcpy(m->name, canon, sizeof m->name);
    pl->nmods++;
    return true;
}

static const uint8_t *dir_entry(const module_t *m, int which, uint32_t *size)
{
    if (rd32(m->opt + 108) <= (uint32_t)which)
        return NULL;
    const uint8_t *d = m->opt + 112 + 8 * which;
    *size = rd32(d + 4);
    return rd32(d) && *size ? d : NULL;
}

/* where an RVA lies in the file (before loading) */
static const uint8_t *file_rva(const module_t *m, uint32_t rva, uint32_t len)
{
    for (int i = 0; i < m->nsect; i++) {
        const uint8_t *s = m->sect + i * 40;
        uint32_t va = rd32(s + 12), raw = rd32(s + 16), ptr = rd32(s + 20);
        if (rva >= va && (uint64_t)rva + len <= (uint64_t)va + raw)
            return m->file->data + ptr + (rva - va);
    }
    if ((uint64_t)rva + len <= rd32(m->opt + 60))
        return m->file->data + rva;
    return NULL;
}

/* the DLL names a module imports (normal and delayed) */
static int imported_dlls(const module_t *m, char names[][32], int max)
{
    int n = 0;
    uint32_t size;
    const uint8_t *d = dir_entry(m, DIR_IMPORT, &size);
    if (d) {
        for (uint32_t off = rd32(d);; off += 20) {
            const uint8_t *desc = file_rva(m, off, 20);
            if (!desc || !rd32(desc + 12) || n >= max)
                break;
            const uint8_t *nm = file_rva(m, rd32(desc + 12), 1);
            if (nm) {
                strlcpy(names[n], (const char *)nm, 32);
                n++;
            }
        }
    }
    d = dir_entry(m, DIR_DELAY, &size);
    if (d) {
        for (uint32_t off = rd32(d);; off += 32) {
            const uint8_t *desc = file_rva(m, off, 32);
            if (!desc || !rd32(desc + 4) || n >= max)
                break;
            const uint8_t *nm = file_rva(m, rd32(desc + 4), 1);
            if (nm) {
                strlcpy(names[n], (const char *)nm, 32);
                n++;
            }
        }
    }
    return n;
}

pe_plan_t *pe_plan(const char *path, char *err, size_t errn)
{
    file_t *f = fs_find(path);
    if (!f) {
        ksnprintf(err, errn, "the file is missing.");
        return NULL;
    }
    pe_plan_t *pl = kzalloc(sizeof *pl);
    if (!pl) {
        ksnprintf(err, errn, "there is not enough memory.");
        return NULL;
    }
    strlcpy(pl->dir, f->name, sizeof pl->dir);
    char *slash = strrchr(pl->dir, '/');
    if (slash)
        *slash = 0;
    else
        pl->dir[0] = 0;
    if (!add_module(pl, f, fs_basename(f->name), err, errn))
        goto fail;
    pl->gui = rd16(pl->mods[0].opt + 68) == 2;
    pl->stack = (uint32_t)CLAMP(rd64(pl->mods[0].opt + 72), 1u << 20, 8u << 20);
    /* the DLLs, breadth first; kernel32 always, as it starts the program */
    file_t *k32 = find_dll(pl, "kernel32.dll");
    if (!k32) {
        ksnprintf(err, errn, "kernel32.dll is missing from " PE_SYSTEM_DIR ".");
        goto fail;
    }
    for (int i = 0; i < pl->nmods; i++) {
        char names[64][32];
        int n = imported_dlls(&pl->mods[i], names, 64);
        if (i == 0)
            strlcpy(names[n++], "kernel32.dll", 32);
        for (int k = 0; k < n; k++) {
            char canon[32];
            canonical(names[k], canon, sizeof canon);
            if (find_module(pl, canon) >= 0)
                continue;
            file_t *d = find_dll(pl, canon);
            if (!d)
                continue;                       /* its functions become "missing" stubs */
            if (!add_module(pl, d, canon, err, errn))
                goto fail;
        }
    }
    if (pl->x64) {                          /* the emulator */
        file_t *e = find_dll(pl, "ribx64.dll");
        if (!e) {
            ksnprintf(err, errn, "ribx64.dll, which runs x64 programs, is missing from " PE_SYSTEM_DIR ".");
            goto fail;
        }
        if (find_module(pl, "ribx64.dll") < 0 && !add_module(pl, e, "ribx64.dll", err, errn))
            goto fail;
    }
    /* where each goes: x64 code first, in 2 MiB blocks of its own that ARM64
     * code may not run (so jumping there leads to the emulator) */
    pl->images = 0;
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < pl->nmods; i++)
            if (pl->mods[i].x64 == (pass == 0)) {
                pl->mods[i].at = pl->images;
                pl->images += ALIGN_UP((size_t)pl->mods[i].size_of_image, 65536);
            }
        if (pass == 0) {
            pl->images = ALIGN_UP(pl->images, 2u << 20);
            pl->x64_size = pl->images;
        }
    }
    return pl;
fail:
    kfree(pl);
    return NULL;
}

size_t pe_plan_size(pe_plan_t *pl) { return pl->images + PE_EXTRA_BYTES; }
size_t pe_plan_x64(pe_plan_t *pl) { return pl->x64_size; }
uint32_t pe_plan_stack(pe_plan_t *pl) { return pl->stack; }
bool pe_plan_gui(pe_plan_t *pl) { return pl->gui; }

void pe_plan_free(pe_plan_t *pl)
{
    if (!pl)
        return;
    kfree(pl);
}

/* ---- loading ------------------------------------------------------------------------- */

typedef struct {
    pe_plan_t *pl;
    uint8_t *mem;                   /* the program's memory, as the kernel sees it */
    uint64_t va;                    /* ... and as the program sees it */
    size_t size;
    uint8_t *thunks;                /* the "missing function" stubs */
    uint64_t thunks_va;
    int nthunks, max_thunks;
    char **names;
    char *err;
    size_t errn;
} ctx_t;

static uint8_t *at(ctx_t *c, const module_t *m, uint32_t rva, uint32_t len)
{
    if ((uint64_t)rva + len > m->size_of_image)
        return NULL;
    return c->mem + m->at + rva;
}

static uint64_t export_lookup(ctx_t *c, int mi, const char *name, uint32_t ordinal, int depth);

/* a stub for a function nobody has: movz x16, #i; movz x8, #SYS_W32_MISSING; svc #0; ret */
static uint64_t missing(ctx_t *c, const char *dll, const char *fn, uint32_t ordinal)
{
    for (int i = 0; i < c->nthunks; i++) {
        char want[96];
        if (fn)
            ksnprintf(want, sizeof want, "%s!%s", dll, fn);
        else
            ksnprintf(want, sizeof want, "%s!#%u", dll, (unsigned)ordinal);
        if (!strcmp(c->names[i], want))
            return c->thunks_va + i * 16;
    }
    if (c->nthunks >= c->max_thunks)
        return c->thunks_va + (c->max_thunks - 1) * 16;
    int i = c->nthunks++;
    char *nm = kmalloc(96);
    if (nm) {
        if (fn)
            ksnprintf(nm, 96, "%s!%s", dll, fn);
        else
            ksnprintf(nm, 96, "%s!#%u", dll, (unsigned)ordinal);
    }
    c->names[i] = nm ? nm : (char *)"?";
    uint32_t code[4] = { 0xD2800000u | ((uint32_t)i << 5) | 16, 0xD2800000u | (SYS_W32_MISSING << 5) | 8,
                         0xD4000001u, 0xD65F03C0u };
    memcpy(c->thunks + i * 16, code, 16);
    return c->thunks_va + i * 16;
}

static uint64_t export_lookup(ctx_t *c, int mi, const char *name, uint32_t ordinal, int depth)
{
    const module_t *m = &c->pl->mods[mi];
    uint32_t dsize;
    const uint8_t *d = dir_entry(m, DIR_EXPORT, &dsize);
    if (!d || depth > 4)
        return 0;
    uint32_t erva = rd32(d);
    const uint8_t *e = at(c, m, erva, 40);
    if (!e)
        return 0;
    uint32_t base = rd32(e + 16), nfuncs = rd32(e + 20), nnames = rd32(e + 24);
    const uint8_t *funcs = at(c, m, rd32(e + 28), nfuncs * 4);
    const uint8_t *names = at(c, m, rd32(e + 32), nnames * 4);
    const uint8_t *ords = at(c, m, rd32(e + 36), nnames * 2);
    if (!funcs)
        return 0;
    int64_t idx = -1;
    if (name) {
        if (!names || !ords)
            return 0;
        int lo = 0, hi = (int)nnames - 1;          /* the names are sorted */
        while (lo <= hi) {
            int mid = (lo + hi) / 2;
            const uint8_t *nm = at(c, m, rd32(names + mid * 4), 1);
            int cmp = nm ? strcmp((const char *)nm, name) : 1;
            if (!cmp) {
                idx = rd16(ords + mid * 2);
                break;
            }
            if (cmp < 0)
                lo = mid + 1;
            else
                hi = mid - 1;
        }
    } else if (ordinal >= base && ordinal - base < nfuncs) {
        idx = ordinal - base;
    }
    if (idx < 0 || (uint32_t)idx >= nfuncs)
        return 0;
    uint32_t rva = rd32(funcs + idx * 4);
    if (!rva)
        return 0;
    if (rva >= erva && rva < erva + dsize) {        /* forwarded: "dll.function" */
        char fwd[128];
        const uint8_t *s = at(c, m, rva, 1);
        if (!s)
            return 0;
        strlcpy(fwd, (const char *)s, sizeof fwd);
        char *dot = strchr(fwd, '.');
        if (!dot)
            return 0;
        *dot = 0;
        char canon[32];
        canonical(fwd, canon, sizeof canon);
        int t = find_module(c->pl, canon);
        if (t < 0)
            return 0;
        if (dot[1] == '#')
            return export_lookup(c, t, NULL, (uint32_t)atoi(dot + 2), depth + 1);
        return export_lookup(c, t, dot + 1, 0, depth + 1);
    }
    return c->va + m->at + rva;
}

static uint64_t resolve(ctx_t *c, const char *dll, const char *fn, uint32_t ordinal)
{
    char canon[32];
    canonical(dll, canon, sizeof canon);
    int t = find_module(c->pl, canon);
    uint64_t a = t >= 0 ? export_lookup(c, t, fn, ordinal, 0) : 0;
    return a ? a : missing(c, dll, fn, ordinal);
}

/* fill in one import address table from its name table */
static bool bind_table(ctx_t *c, const module_t *m, const char *dll, uint32_t names_rva, uint32_t iat_rva)
{
    for (uint32_t i = 0;; i++) {
        uint8_t *nt = at(c, m, names_rva + i * 8, 8), *iat = at(c, m, iat_rva + i * 8, 8);
        if (!nt || !iat)
            return false;
        uint64_t v = rd64(nt);
        if (!v)
            return true;
        uint64_t addr;
        if (v >> 63) {
            addr = resolve(c, dll, NULL, (uint32_t)(v & 0xFFFF));
        } else {
            const uint8_t *hn = at(c, m, (uint32_t)v, 3);
            if (!hn)
                return false;
            addr = resolve(c, dll, (const char *)hn + 2, 0);
        }
        memcpy(iat, &addr, 8);
    }
}

static bool bind_imports(ctx_t *c, const module_t *m)
{
    uint32_t size;
    const uint8_t *d = dir_entry(m, DIR_IMPORT, &size);
    if (d) {
        for (uint32_t off = rd32(d);; off += 20) {
            const uint8_t *desc = at(c, m, off, 20);
            if (!desc)
                return false;
            if (!rd32(desc + 12))
                break;
            const uint8_t *nm = at(c, m, rd32(desc + 12), 1);
            uint32_t ilt = rd32(desc) ? rd32(desc) : rd32(desc + 16);
            if (!nm || !bind_table(c, m, (const char *)nm, ilt, rd32(desc + 16)))
                return false;
        }
    }
    d = dir_entry(m, DIR_DELAY, &size);
    if (d) {
        for (uint32_t off = rd32(d);; off += 32) {
            const uint8_t *desc = at(c, m, off, 32);
            if (!desc)
                return false;
            if (!rd32(desc + 4))
                break;
            const uint8_t *nm = at(c, m, rd32(desc + 4), 1);
            if (!nm || !bind_table(c, m, (const char *)nm, rd32(desc + 16), rd32(desc + 12)))
                return false;
            char canon[32];
            canonical((const char *)nm, canon, sizeof canon);
            int t = find_module(c->pl, canon);
            uint8_t *hmod = rd32(desc + 8) ? at(c, m, rd32(desc + 8), 8) : NULL;
            if (hmod && t >= 0) {
                uint64_t h = c->va + c->pl->mods[t].at;
                memcpy(hmod, &h, 8);
            }
        }
    }
    return true;
}

static bool map_module(ctx_t *c, const module_t *m)
{
    uint8_t *base = c->mem + m->at;
    memcpy(base, m->file->data, MIN(rd32(m->opt + 60), (uint32_t)m->size_of_image));
    for (int i = 0; i < m->nsect; i++) {
        const uint8_t *s = m->sect + i * 40;
        uint32_t va = rd32(s + 12), vsize = rd32(s + 8), raw = rd32(s + 16), ptr = rd32(s + 20);
        uint32_t n = vsize ? MIN(raw, vsize) : raw;
        if ((uint64_t)va + n > m->size_of_image)
            n = va < m->size_of_image ? m->size_of_image - va : 0;
        if (n)
            memcpy(base + va, m->file->data + ptr, n);
    }
    /* relocations */
    uint64_t delta = c->va + m->at - m->pref_base;
    uint32_t size;
    const uint8_t *d = dir_entry(m, DIR_RELOC, &size);
    if (d && delta) {
        uint32_t rva = rd32(d), end = rva + size;
        while (rva + 8 <= end) {
            const uint8_t *blk = at(c, m, rva, 8);
            if (!blk)
                return false;
            uint32_t page = rd32(blk), bsize = rd32(blk + 4);
            if (bsize < 8 || rva + bsize > end)
                break;
            for (uint32_t k = 8; k + 2 <= bsize; k += 2) {
                uint16_t e = rd16(blk + k);
                int type = e >> 12;
                uint32_t off = page + (e & 0xFFF);
                if (type == 0)
                    continue;
                uint8_t *p = at(c, m, off, type == 10 ? 8 : 4);
                if (!p)
                    return false;
                if (type == 10) {
                    uint64_t v = rd64(p) + delta;
                    memcpy(p, &v, 8);
                } else if (type == 3) {
                    uint32_t v = rd32(p) + (uint32_t)delta;
                    memcpy(p, &v, 4);
                } else {
                    ksnprintf(c->err, c->errn, "%s uses a kind of relocation RibOS does not know (%d).", m->name, type);
                    return false;
                }
            }
            rva += bsize;
        }
    }
    return true;
}

/* the per-process area after the images: start block, TEB, PEB, TLS, stubs */
#define AREA_START   0
#define AREA_TEB     (64 * 1024)
#define AREA_PEB     (AREA_TEB + 8192)
#define AREA_TLS     (AREA_PEB + 4096)
#define AREA_TLS_MAX (128 * 1024)
#define AREA_THUNKS  (AREA_TLS + AREA_TLS_MAX)
#define MAX_THUNKS   2048

bool pe_load(pe_plan_t *pl, uint8_t *mem, uint64_t va, size_t size, const char *cmdline_args, uint32_t pid,
             uint64_t stack_top, pe_result_t *out, char *err, size_t errn)
{
    _Static_assert(AREA_THUNKS + MAX_THUNKS * 16 <= PE_EXTRA_BYTES, "PE_EXTRA_BYTES too small");
    _Static_assert(sizeof(ribos_pe_start_t) <= AREA_TEB, "start block too big");
    ctx_t c = { .pl = pl, .mem = mem, .va = va, .size = size, .err = err, .errn = errn };
    uint8_t *area = mem + pl->images;
    uint64_t area_va = va + pl->images;
    c.thunks = area + AREA_THUNKS;
    c.thunks_va = area_va + AREA_THUNKS;
    c.max_thunks = MAX_THUNKS;
    c.names = kzalloc(MAX_THUNKS * sizeof(char *));
    if (!c.names) {
        ksnprintf(err, errn, "there is not enough memory.");
        return false;
    }
    for (int i = 0; i < pl->nmods; i++)
        if (!map_module(&c, &pl->mods[i])) {
            if (!err[0])
                ksnprintf(err, errn, "%s is damaged.", pl->mods[i].name);
            goto fail;
        }
    for (int i = 0; i < pl->nmods; i++)
        if (!bind_imports(&c, &pl->mods[i])) {
            ksnprintf(err, errn, "the import table of %s is damaged.", pl->mods[i].name);
            goto fail;
        }

    ribos_pe_start_t *st = (ribos_pe_start_t *)(area + AREA_START);
    module_t *exe = &pl->mods[0];
    st->image_base = va + exe->at;
    st->entry = st->image_base + rd32(exe->opt + 16);
    st->teb = area_va + AREA_TEB;
    st->peb = area_va + AREA_PEB;
    st->stack_base = stack_top;
    st->stack_limit = stack_top - pl->stack;
    st->gui = pl->gui;
    st->pid = pid;
    /* C:\path\prog.exe, with backslashes */
    char win[FS_PATH_MAX + 4];
    ksnprintf(win, sizeof win, "C:\\%s", exe->file->name);
    for (char *s = win; *s; s++)
        if (*s == '/')
            *s = '\\';
    strlcpy(st->exe_path, win, sizeof st->exe_path);
    if (strchr(win, ' '))
        ksnprintf(st->cmdline, sizeof st->cmdline, "\"%s\"", win);
    else
        strlcpy(st->cmdline, win, sizeof st->cmdline);
    if (cmdline_args && *cmdline_args) {
        strlcat(st->cmdline, " ", sizeof st->cmdline);
        strlcat(st->cmdline, cmdline_args, sizeof st->cmdline);
    }
    st->nmods = pl->nmods;
    for (int i = 0; i < pl->nmods; i++) {
        st->mods[i].base = va + pl->mods[i].at;
        st->mods[i].size = pl->mods[i].size_of_image;
        strlcpy(st->mods[i].name, pl->mods[i].name, sizeof st->mods[i].name);
    }
    /* DLL entry points, the ones loaded last (needed by the others) first */
    for (int i = pl->nmods - 1; i >= 1; i--) {
        uint32_t ep = rd32(pl->mods[i].opt + 16);
        if (ep && st->ninit < RIBOS_PE_MAX_INIT) {
            st->init[st->ninit].fn = va + pl->mods[i].at + ep;
            st->init[st->ninit].module = va + pl->mods[i].at;
            st->ninit++;
        }
    }

    /* thread-local storage of the program */
    uint64_t tls_array_va = area_va + AREA_TLS, tls_block_va = tls_array_va + 64;
    uint32_t tsize;
    const uint8_t *td = dir_entry(exe, DIR_TLS, &tsize);
    if (td) {
        const uint8_t *t = at(&c, exe, rd32(td), 40);
        if (t) {
            uint64_t start = rd64(t), end = rd64(t + 8), index = rd64(t + 16), cbs = rd64(t + 24);
            uint32_t zero = rd32(t + 32);
            uint64_t len = end > start ? end - start : 0;
            if (len + zero + 64 <= AREA_TLS_MAX && start >= va && end <= va + pl->images) {
                memcpy(area + AREA_TLS + 64, mem + (start - va), len);
                memcpy(area + AREA_TLS, &tls_block_va, 8);
            }
            if (index >= va && index + 4 <= va + pl->images)
                memset(mem + (index - va), 0, 4);
            for (int k = 0; cbs >= va && cbs + 8 * (k + 1) <= va + pl->images && k < 16; k++) {
                uint64_t fn = rd64(mem + (cbs - va) + 8 * k);
                if (!fn || st->ninit >= RIBOS_PE_MAX_INIT)
                    break;
                st->init[st->ninit].fn = fn;
                st->init[st->ninit].module = st->image_base;
                st->ninit++;
            }
        }
    }
    /* TEB and PEB, as far as programs look at them */
    uint8_t *teb = area + AREA_TEB, *peb = area + AREA_PEB;
    uint64_t v;
    v = stack_top;                    memcpy(teb + 0x08, &v, 8);
    v = stack_top - pl->stack;        memcpy(teb + 0x10, &v, 8);
    v = st->teb;                      memcpy(teb + 0x30, &v, 8);
    v = pid;                          memcpy(teb + 0x40, &v, 8);
    v = pid + 1;                      memcpy(teb + 0x48, &v, 8);
    v = tls_array_va;                 memcpy(teb + 0x58, &v, 8);
    v = st->peb;                      memcpy(teb + 0x60, &v, 8);
    v = st->image_base;               memcpy(peb + 0x10, &v, 8);

    out->start = area_va + AREA_START;
    out->teb = st->teb;
    out->entry = resolve(&c, "kernel32.dll", "RibStartProcess", 0);
    if (out->entry >= c.thunks_va && out->entry < c.thunks_va + MAX_THUNKS * 16) {
        ksnprintf(err, errn, "kernel32.dll is not RibOS's own.");
        goto fail;
    }
    out->images_end = va + pl->images + PE_EXTRA_BYTES;
    st->x64_base = va;
    st->x64_end = va + pl->x64_size;
    out->x64_size = pl->x64_size;
    out->x64_enter = pl->x64 ? resolve(&c, "ribx64.dll", "RibX64Enter", 0) : 0;
    out->missing = c.names;
    out->nmissing = c.nthunks;
    kprintf("pe: %s: %d modules, %d missing functions\n", exe->name, pl->nmods, c.nthunks);
    for (int i = 0; i < c.nthunks && i < 40; i++)
        kprintf("pe:   missing %s\n", c.names[i]);
    return true;
fail:
    for (int i = 0; i < c.nthunks; i++)
        if (c.names[i] && c.names[i][0] != '?')
            kfree(c.names[i]);
    kfree(c.names);
    return false;
}

void pe_free_missing(char **names, int n)
{
    if (!names)
        return;
    for (int i = 0; i < n; i++)
        if (names[i] && names[i][0] != '?')
            kfree(names[i]);
    kfree(names);
}
