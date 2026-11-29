/* RibOS - kernel-mode drivers (.sys files).
 *
 * A driver is a PE file like a DLL, built for ARM64 with subsystem "native",
 * that imports what it needs from ntoskrnl.exe, the name Windows drivers use
 * for the kernel. At start-up RibOS loads every .sys file in
 * C:\Windows\System32\drivers into kernel memory: it copies the sections,
 * applies the relocations, points each import at the kernel function of that
 * name (the table below, plus the platform's own in ntos_arch_exports), then
 * calls the driver's DriverEntry. A driver that imports a function the kernel
 * doesn't have is not started, and the log says which function.
 *
 * Drivers run in the kernel, with the kernel's privileges: a crashing
 * driver brings RibOS down, as on Windows. See win32/ddk/ntddk.h for the
 * driver's side. */
#include "kernel.h"
#include "drivers.h"
#include "fs.h"
#include "gui.h"
#include "ntos.h"
#include "user.h"

#define DRIVERS_DIR "Windows/System32/drivers"
#define MAX_DRIVERS 16

static inline uint16_t rd16(const uint8_t *p) { return p[0] | (p[1] << 8); }
static inline uint32_t rd32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static inline uint64_t rd64(const uint8_t *p) { return rd32(p) | ((uint64_t)rd32(p + 4) << 32); }

/* the driver's DRIVER_OBJECT (win32/ddk/ntddk.h) */
typedef struct {
    uint16_t length, max_length;
    uint16_t *buffer;
} unicode_string_t;

typedef struct driver_object {
    int16_t  type, size;
    uint32_t flags;
    void    *start;
    uint32_t image_size, reserved;
    unicode_string_t name;
    void   (*unload)(struct driver_object *);
    const char *description;
} driver_object_t;

typedef struct {
    char     file[FS_NAME_MAX + 1];
    char     description[48];
    char     status[64];
    bool     running;
    uint64_t base;
    uint32_t size;
    driver_object_t obj;
    uint16_t name16[48];
} driver_t;

static driver_t drivers[MAX_DRIVERS];
static int ndrivers;

/* ---- what the kernel exports ------------------------------------------------------- */

static uint32_t nt_DbgPrint(const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    kvsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    kprintf("%s", buf);
    return 0;
}

static void *nt_ExAllocatePoolWithTag(int type, size_t n, uint32_t tag) { return kmalloc(n); }
static void *nt_ExAllocatePool2(uint64_t flags, size_t n, uint32_t tag) { return kzalloc(n); }
static void nt_ExFreePoolWithTag(void *p, uint32_t tag) { kfree(p); }
static void nt_ExFreePool(void *p) { kfree(p); }
static void *nt_MmAllocateContiguousMemory(size_t n, uint64_t highest) { return kmalloc_aligned(n, 4096); }
static uint64_t nt_MmGetPhysicalAddress(void *p) { return (uintptr_t)p; }   /* RibOS maps memory 1:1 */

static void nt_KeStallExecutionProcessor(uint32_t us)
{
    uint32_t start = timer_ms(), wait = (us + 999) / 1000;     /* RibOS's clock counts milliseconds */
    while (timer_ms() - start < wait)
        ;
}

static void nt_KeQuerySystemTime(int64_t *t)
{
    rtc_time_t tm;
    rtc_read(&tm);
    *t = (int64_t)rtc_to_unix(&tm) * 10000000 + 116444736000000000LL;   /* 100 ns since 1601 */
}

static uint32_t nt_KeQueryTimeIncrement(void) { return 10000; }            /* 1 ms ticks */

static void nt_RtlInitUnicodeString(unicode_string_t *u, const uint16_t *s)
{
    size_t n = 0;
    while (s && s[n])
        n++;
    u->buffer = (uint16_t *)s;
    u->length = n * 2;
    u->max_length = s ? n * 2 + 2 : 0;
}

static uint32_t nt_RtlRandomEx(uint32_t *seed)
{
    *seed = *seed * 1103515245 + 12345 + rand32();
    return *seed & 0x7FFFFFFF;
}

static int nt_snprintf(char *buf, size_t n, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = kvsnprintf(buf, n, fmt, ap);
    va_end(ap);
    return r;
}

static char *nt_strncpy(char *d, const char *s, size_t n)
{
    size_t i = 0;
    for (; i < n && s[i]; i++)
        d[i] = s[i];
    for (; i < n; i++)
        d[i] = 0;
    return d;
}

static size_t nt_strlen(const char *s) { return strlen(s); }
static int nt_memcmp(const void *a, const void *b, size_t n) { return memcmp(a, b, n); }
static void *nt_memcpy(void *d, const void *s, size_t n) { return memcpy(d, s, n); }
static void *nt_memmove(void *d, const void *s, size_t n) { return memmove(d, s, n); }
static void *nt_memset(void *d, int c, size_t n) { return memset(d, c, n); }

#define E(n) { #n, (void *)nt_##n }
static const ntos_export_t exports[] = {
    E(DbgPrint), E(ExAllocatePoolWithTag), E(ExAllocatePool2), E(ExFreePoolWithTag), E(ExFreePool),
    E(MmAllocateContiguousMemory), E(MmGetPhysicalAddress), E(KeStallExecutionProcessor),
    E(KeQuerySystemTime), E(KeQueryTimeIncrement), E(RtlInitUnicodeString), E(RtlRandomEx),
    { "_snprintf", (void *)nt_snprintf }, E(strncpy), E(strlen), E(memcmp), E(memcpy), E(memmove), E(memset),
};

static void *find_export(const char *name)
{
    for (unsigned i = 0; i < ARRAY_SIZE(exports); i++)
        if (!strcmp(exports[i].name, name))
            return exports[i].fn;
    for (int i = 0; i < ntos_arch_export_count; i++)
        if (!strcmp(ntos_arch_exports[i].name, name))
            return ntos_arch_exports[i].fn;
    return NULL;
}

/* ---- loading ------------------------------------------------------------------------ */

/* loads one driver into kernel memory; on failure, says why in d->status */
static bool load(driver_t *d, const uint8_t *f, size_t n)
{
    if (n < 0x40 || f[0] != 'M' || f[1] != 'Z' || rd32(f + 0x3C) > n - 0x108 ||
        memcmp(f + rd32(f + 0x3C), "PE\0\0", 4)) {
        strlcpy(d->status, "not a PE file", sizeof d->status);
        return false;
    }
    const uint8_t *nt = f + rd32(f + 0x3C), *opt = nt + 24;
    if (rd16(nt + 4) != 0xAA64 || rd16(opt) != 0x20B) {
        strlcpy(d->status, "not made for ARM64", sizeof d->status);
        return false;
    }
    if (rd16(opt + 68) != 1) {
        strlcpy(d->status, "not a driver (subsystem is not native)", sizeof d->status);
        return false;
    }
    uint32_t image = rd32(opt + 56), headers = rd32(opt + 60), ndirs = rd32(opt + 108);
    int nsect = rd16(nt + 6);
    const uint8_t *sect = opt + rd16(nt + 20);
    if (image > 16 * 1024 * 1024 || headers > n || (size_t)(sect - f) + nsect * 40 > n) {
        strlcpy(d->status, "damaged headers", sizeof d->status);
        return false;
    }
    uint8_t *base = kmalloc_aligned(ALIGN_UP(image, 4096), 4096);   /* drivers stay loaded */
    if (!base) {
        strlcpy(d->status, "not enough memory", sizeof d->status);
        return false;
    }
    memset(base, 0, image);
    memcpy(base, f, headers);
    for (int i = 0; i < nsect; i++, sect += 40) {
        uint32_t va = rd32(sect + 12), raw = rd32(sect + 16), off = rd32(sect + 20);
        if (va > image || raw > image - va || off > n || raw > n - off) {
            strlcpy(d->status, "damaged section", sizeof d->status);
            return false;
        }
        memcpy(base + va, f + off, raw);
    }
#define DIR(i) (ndirs > (i) ? rd32(opt + 112 + (i) * 8) : 0)
#define DIRSZ(i) (ndirs > (i) ? rd32(opt + 116 + (i) * 8) : 0)
    /* relocations */
    int64_t delta = (int64_t)((uintptr_t)base - rd64(opt + 24));
    for (uint32_t r = DIR(5), end = r + DIRSZ(5); delta && r + 8 <= end && end <= image;) {
        uint32_t page = rd32(base + r), size = rd32(base + r + 4);
        if (size < 8 || r + size > end)
            break;
        for (uint32_t k = 8; k + 2 <= size; k += 2) {
            uint16_t e = rd16(base + r + k);
            uint32_t at = page + (e & 0xFFF);
            if (e >> 12 == 10 && at + 8 <= image)
                *(uint64_t *)(base + at) += delta;
        }
        r += size;
    }
    /* imports, all from the kernel */
    for (uint32_t imp = DIR(1); imp && imp + 20 <= image; imp += 20) {
        uint32_t lookup = rd32(base + imp), name = rd32(base + imp + 12), iat = rd32(base + imp + 16);
        if (!name)
            break;
        const char *dll = (const char *)base + name;
        if (strcasecmp(dll, "ntoskrnl.exe") && strcasecmp(dll, "hal.dll")) {
            ksnprintf(d->status, sizeof d->status, "needs %s", dll);
            return false;
        }
        for (uint32_t k = 0;; k += 8) {
            uint64_t ent = rd64(base + (lookup ? lookup : iat) + k);
            if (!ent)
                break;
            if (ent >> 63 || (uint32_t)ent + 2 >= image) {
                strlcpy(d->status, "imports by number", sizeof d->status);
                return false;
            }
            const char *fn = (const char *)base + (uint32_t)ent + 2;
            void *p = find_export(fn);
            if (!p) {
                ksnprintf(d->status, sizeof d->status, "needs %s, which RibOS doesn't have", fn);
                return false;
            }
            *(uint64_t *)(base + iat + k) = (uintptr_t)p;
        }
    }
    arch_sync_icache(base, image);

    d->base = (uintptr_t)base;
    d->size = image;
    driver_object_t *o = &d->obj;
    o->type = 4;
    o->size = sizeof *o;
    o->start = base;
    o->image_size = image;
    const char *prefix = "\\Driver\\";
    int k = 0;
    for (const char *s = prefix; *s; s++)
        d->name16[k++] = *s;
    for (const char *s = d->file; *s && *s != '.' && k < 47; s++)
        d->name16[k++] = *s;
    d->name16[k] = 0;
    nt_RtlInitUnicodeString(&o->name, d->name16);

    uint32_t entry = rd32(opt + 16);
    if (!entry || entry >= image) {
        strlcpy(d->status, "no DriverEntry", sizeof d->status);
        return false;
    }
    int32_t (*driver_entry)(driver_object_t *, unicode_string_t *) = (void *)(base + entry);
    static uint16_t reg[] = u"\\Registry\\Machine\\System\\CurrentControlSet\\Services";
    unicode_string_t regpath;
    nt_RtlInitUnicodeString(&regpath, reg);
    int32_t status = driver_entry(o, &regpath);
    if (o->description)
        strlcpy(d->description, o->description, sizeof d->description);
    if (status < 0) {
        ksnprintf(d->status, sizeof d->status, "DriverEntry failed (%08x)", (unsigned)status);
        return false;
    }
    strlcpy(d->status, "Running", sizeof d->status);
    return true;
}

void ntos_load_drivers(void)
{
    file_t *list[MAX_DRIVERS];
    int n = fs_list(DRIVERS_DIR, list, MAX_DRIVERS, false);
    for (int i = 0; i < n && ndrivers < MAX_DRIVERS; i++) {
        const char *base = fs_basename(list[i]->name), *dot = strrchr(base, '.');
        if (list[i]->dir || !dot || strcasecmp(dot, ".sys"))
            continue;
        driver_t *d = &drivers[ndrivers++];
        strlcpy(d->file, base, sizeof d->file);
        d->running = fs_load(list[i]) && load(d, list[i]->data, list[i]->size);
        kprintf("ntos: %s at %p: %s\n", d->file, (void *)(uintptr_t)d->base, d->status);
    }
    if (ndrivers)
        boot_log("Drivers: %d loaded from C:\\Windows\\System32\\drivers", ntos_running_count());
}

int ntos_driver_count(void) { return ndrivers; }

int ntos_running_count(void)
{
    int n = 0;
    for (int i = 0; i < ndrivers; i++)
        n += drivers[i].running;
    return n;
}

void ntos_driver_info(int i, const char **file, const char **description, const char **status, uint64_t *base,
                      uint32_t *size)
{
    driver_t *d = &drivers[i];
    *file = d->file;
    *description = d->description[0] ? d->description : "";
    *status = d->status;
    *base = d->base;
    *size = d->size;
}
