/* RibOS - file system.
 *
 * On-disk format ("RibFS 1") on the first disk:
 *   sector 0:  "RIBFS1\0\0", u32 version, u32 file count, u32 data bytes, u32 checksum
 *   sector 1+: for each file: char name[32], u32 size, size bytes of data
 * The whole volume is rewritten on every change, which is fine for the
 * small text files RibOS 1.0 creates. RibOS only ever writes to a disk that
 * already carries this signature (see tools/mkdisk.py or the FORMAT command),
 * so it will never touch a disk with another operating system on it. */
#include "fs.h"
#include "drivers.h"

#define MAX_VOLUME_BYTES (2u * 1024 * 1024)

static file_t files[FS_MAX_FILES];
static int nfiles;
static blockdev_t *disk;
static bool mounted;
static char status[80] = "No disk";

typedef struct {
    char     magic[8];
    uint32_t version, count, bytes, checksum;
} __attribute__((packed)) super_t;

static const char readme[] =
    "Welcome to RibOS 3.1!\n"
    "\n"
    "RibOS is a small operating system written from scratch: its own\n"
    "kernel, memory manager, drivers, network stack and windowing system.\n"
    "\n"
    "Getting around\n"
    "--------------\n"
    "* Program Manager keeps your programs in groups. Double-click an\n"
    "  icon to start a program, or a group icon to open the group.\n"
    "* Drag a window by its title bar, or drag its border to resize it.\n"
    "* The arrows on the right of a title bar shrink a window to an icon\n"
    "  on the desktop or enlarge it to fill the screen. Double-click an\n"
    "  icon to bring the window back.\n"
    "* The box on the left of a title bar opens the control menu;\n"
    "  double-click it to close the window.\n"
    "* Ctrl+Esc, or a double-click on the desktop, shows the Task List:\n"
    "  switch programs, or cascade and tile the windows.\n"
    "* Alt+Tab switches windows, Alt+F4 closes one, F10 opens the menus.\n"
    "* Control Panel changes the colours, the desktop pattern and how the\n"
    "  mouse behaves.\n"
    "\n"
    "Try the Terminal (in Main): type HELP, PING 10.0.2.2 or IPCONFIG.\n"
    "\n"
    "Files are kept in memory. If your computer has a RibFS disk they\n"
    "are saved on it too: use Disk > Format Disk in File Manager once.\n";

static const char roadmap[] =
    "RibOS roadmap\n"
    "=============\n"
    "\n"
    "1.0  Kernel for arm64 and x86, drivers, networking (DHCP, DNS,\n"
    "     ping), tiled windows and the first programs.\n"
    "3.1  Overlapping windows, Program Manager, File Manager, Control\n"
    "     Panel, colour schemes, Patience and Mines; a UEFI ISO for\n"
    "     arm64 machines and UTM on the Mac.\n"
    "\n"
    "Next ideas:\n"
    "- TCP and a tiny web browser\n"
    "- user-mode programs loaded from disk, with system calls\n"
    "- a FAT file system to share files with other computers\n"
    "- sound, more CPU cores\n"
    "- running directly on Apple silicon Macs\n";

bool fs_valid_name(const char *name)
{
    size_t n = strlen(name);
    if (n == 0 || n >= FS_NAME_MAX)
        return false;
    for (size_t i = 0; i < n; i++)
        if (!isalnum(name[i]) && !strchr("._-~!$", name[i]))
            return false;
    return true;
}

void fs_normalize(const char *in, char *out)
{
    while (isspace(*in))
        in++;
    int n = 0;
    for (; *in && n < FS_NAME_MAX - 1; in++)
        out[n++] = toupper(*in);
    while (n && isspace(out[n - 1]))
        n--;
    out[n] = 0;
}

int fs_count(void) { return nfiles; }
file_t *fs_get(int i) { return (i >= 0 && i < nfiles) ? &files[i] : NULL; }

file_t *fs_find(const char *name)
{
    char n[FS_NAME_MAX];
    fs_normalize(name, n);
    for (int i = 0; i < nfiles; i++)
        if (!strcmp(files[i].name, n))
            return &files[i];
    return NULL;
}

static file_t *put(const char *name, const void *data, uint32_t size)
{
    char n[FS_NAME_MAX];
    fs_normalize(name, n);
    if (!fs_valid_name(n))
        return NULL;
    file_t *f = fs_find(n);
    if (!f) {
        if (nfiles >= FS_MAX_FILES)
            return NULL;
        f = &files[nfiles++];
        memset(f, 0, sizeof *f);
        strlcpy(f->name, n, sizeof f->name);
    }
    uint8_t *copy = kmalloc(size + 1);
    if (!copy)
        return NULL;
    memcpy(copy, data, size);
    copy[size] = 0;
    kfree(f->data);
    f->data = copy;
    f->size = size;
    return f;
}

file_t *fs_write(const char *name, const void *data, uint32_t size)
{
    if (fs_bytes_used() + size > MAX_VOLUME_BYTES - 64 * 1024)
        return NULL;
    file_t *f = put(name, data, size);
    if (f)
        fs_sync();
    return f;
}

bool fs_delete(const char *name)
{
    file_t *f = fs_find(name);
    if (!f)
        return false;
    kfree(f->data);
    int i = f - files;
    memmove(&files[i], &files[i + 1], (nfiles - i - 1) * sizeof(file_t));
    nfiles--;
    fs_sync();
    return true;
}

bool fs_rename(const char *from, const char *to)
{
    char n[FS_NAME_MAX];
    fs_normalize(to, n);
    file_t *f = fs_find(from);
    if (!f || !fs_valid_name(n) || fs_find(n))
        return false;
    strlcpy(f->name, n, sizeof f->name);
    fs_sync();
    return true;
}

uint32_t fs_bytes_used(void)
{
    uint32_t total = 0;
    for (int i = 0; i < nfiles; i++)
        total += files[i].size + FS_NAME_MAX + 4;
    return total;
}

static uint32_t checksum(const uint8_t *p, uint32_t n)
{
    uint32_t h = 2166136261u;      /* FNV-1a */
    for (uint32_t i = 0; i < n; i++)
        h = (h ^ p[i]) * 16777619u;
    return h;
}

static bool disk_io(bool write, uint32_t lba, uint8_t *buf, uint32_t sectors)
{
    if (lba + sectors > disk->sectors)
        return false;
    while (sectors) {
        uint32_t n = sectors > 128 ? 128 : sectors;
        bool ok = write ? disk->write(disk, lba, n, buf) : disk->read(disk, lba, n, buf);
        if (!ok)
            return false;
        lba += n;
        buf += n * 512;
        sectors -= n;
    }
    return true;
}

static bool write_volume(void)
{
    uint32_t bytes = fs_bytes_used();
    uint32_t sectors = (bytes + 511) / 512;
    uint8_t *buf = kzalloc(sectors * 512 + 512);
    if (!buf)
        return false;
    uint8_t *p = buf;
    for (int i = 0; i < nfiles; i++) {
        memcpy(p, files[i].name, FS_NAME_MAX);
        memcpy(p + FS_NAME_MAX, &files[i].size, 4);
        memcpy(p + FS_NAME_MAX + 4, files[i].data, files[i].size);
        p += FS_NAME_MAX + 4 + files[i].size;
    }
    uint8_t sector[512];
    memset(sector, 0, sizeof sector);
    super_t *s = (super_t *)sector;
    memcpy(s->magic, "RIBFS1\0\0", 8);
    s->version = 1;
    s->count = nfiles;
    s->bytes = bytes;
    s->checksum = checksum(buf, bytes);
    bool ok = disk_io(true, 1, buf, sectors) && disk_io(true, 0, sector, 1);
    kfree(buf);
    return ok;
}

bool fs_sync(void)
{
    if (!mounted)
        return false;
    bool ok = write_volume();
    ksnprintf(status, sizeof status, ok ? "Saved to %s" : "Write error on %s", disk->name);
    return ok;
}

static void mount(void)
{
    uint8_t sector[512];
    if (!disk_io(false, 0, sector, 1)) {
        strlcpy(status, "Disk read error", sizeof status);
        return;
    }
    super_t *s = (super_t *)sector;
    if (memcmp(s->magic, "RIBFS1", 6)) {
        ksnprintf(status, sizeof status, "%s: not a RibFS disk", disk->name);
        return;
    }
    mounted = true;
    if (s->count == 0) {            /* freshly formatted: store the default files */
        fs_sync();
        ksnprintf(status, sizeof status, "RibFS on %s (new)", disk->name);
        return;
    }
    if (s->bytes > MAX_VOLUME_BYTES || s->count > FS_MAX_FILES) {
        strlcpy(status, "RibFS volume damaged", sizeof status);
        mounted = false;
        return;
    }
    uint32_t sectors = (s->bytes + 511) / 512;
    uint8_t *buf = kmalloc(sectors * 512 + 512);
    if (!buf || !disk_io(false, 1, buf, sectors) || checksum(buf, s->bytes) != s->checksum) {
        strlcpy(status, "RibFS volume damaged", sizeof status);
        mounted = false;
        kfree(buf);
        return;
    }
    for (int i = 0; i < nfiles; i++)
        kfree(files[i].data);
    nfiles = 0;
    uint8_t *p = buf, *end = buf + s->bytes;
    for (uint32_t i = 0; i < s->count && p + FS_NAME_MAX + 4 <= end; i++) {
        char name[FS_NAME_MAX];
        uint32_t size;
        memcpy(name, p, FS_NAME_MAX);
        name[FS_NAME_MAX - 1] = 0;
        memcpy(&size, p + FS_NAME_MAX, 4);
        p += FS_NAME_MAX + 4;
        if (p + size > end)
            break;
        put(name, p, size);
        p += size;
    }
    kfree(buf);
    ksnprintf(status, sizeof status, "RibFS on %s, %d files", disk->name, nfiles);
}

/* A disk we may format: writable, and not a CD image (ISO 9660 "CD001"). */
static bool formattable(blockdev_t *b)
{
    if (b->readonly || b->sectors < 128)
        return false;
    uint8_t sector[512];
    if (!b->read(b, 64, 1, sector))
        return false;
    return memcmp(sector + 1, "CD001", 5) != 0;
}

bool fs_format(void)
{
    if (!mounted) {
        disk = NULL;
        for (int i = 0; i < block_count() && !disk; i++)
            if (formattable(block_get(i)))
                disk = block_get(i);
    }
    if (!disk)
        return false;
    mounted = true;
    bool ok = fs_sync();
    if (ok)
        ksnprintf(status, sizeof status, "RibFS on %s (formatted)", disk->name);
    return ok;
}

bool fs_disk_mounted(void) { return mounted; }
const char *fs_disk_name(void) { return disk ? disk->name : "none"; }
const char *fs_disk_status(void) { return status; }

void fs_init(void)
{
    put("README.TXT", readme, sizeof readme - 1);
    put("ROADMAP.TXT", roadmap, sizeof roadmap - 1);
    /* use the first disk that holds RibFS; otherwise remember the first
     * disk only to report on it */
    for (int i = 0; i < block_count() && !mounted; i++) {
        disk = block_get(i);
        mount();
    }
    if (!mounted) {
        disk = block_count() ? block_get(0) : NULL;
        if (disk)
            strlcpy(status, "Files are in memory only (no RibFS disk: use Format disk)", sizeof status);
    }
    kprintf("fs: %s\n", status);
}
