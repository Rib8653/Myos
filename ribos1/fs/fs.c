/* RibOS - file system.
 *
 * Files and folders live in memory under their full path ("Documents/Letter
 * to Sam.txt"): names keep their capitals, but are found whatever the case.
 * A folder is an entry of its own. Names starting with "$" are hidden; the
 * Trash keeps deleted items in "$Trash", each named after the path it came
 * from with "\" in place of "/".
 *
 * On-disk format ("RibFS 3"):
 *   sector 0:            "RIBFS3\0\0", u32 version, u32 entry count, u32 table bytes,
 *                        u32 table checksum, u32 table copy (0 or 1), u32 generation
 *   sectors 1-1024:      table copy 0; sectors 1025-2048: table copy 1
 *   sectors 2049-:       file contents, each file in one run of sectors
 * A table entry: u16 path length, u8 flags (1 = folder), u8 0, u32 size,
 * u32 modified (seconds since 1970), u32 first sector, path.
 * Saving writes the contents of changed files to free sectors, then the
 * table to the copy not in use, then sector 0, so a save cut short leaves
 * the previous table intact. Only files that are opened are read.
 *
 * RibFS 1 and 2 volumes (the whole volume in one piece after sector 0) are
 * read and converted. RibOS only ever writes to a disk that already carries
 * a RibFS signature (see tools/mkdisk.py or Format), so it never touches a
 * disk with another operating system on it. */
#include "fs.h"
#include "drivers.h"

#define OLD_MAX_BYTES (24u * 1024 * 1024)        /* RibFS 1 and 2 */
#define TABLE_SECTORS 1024
#define DATA_START    (1 + 2 * TABLE_SECTORS)
#define RAM_TOTAL     (256ull * 1024 * 1024)    /* nominal size without a disk */

static file_t files[FS_MAX_ENTRIES];
static int nfiles;
static blockdev_t *disk;
static bool mounted;
static char status[80] = "No disk";

typedef struct {
    char     magic[8];
    uint32_t version, count, bytes, checksum;
    uint32_t slot, generation;                  /* RibFS 3 */
} __attribute__((packed)) super_t;
static uint32_t generation, slot;

static const char readme[] =
    "Welcome to RibOS 10!\n"
    "\n"
    "RibOS is a small operating system written from scratch: its own\n"
    "kernel, memory manager, drivers, network stack and windowing system.\n"
    "\n"
    "Getting around\n"
    "--------------\n"
    "* Click Start (bottom left) for your programs and tiles, or type\n"
    "  in the search box next to it. The logo key (Command on a Mac) or\n"
    "  Ctrl+Esc opens Start too.\n"
    "* The taskbar has a button for each program: click to switch, rest\n"
    "  the pointer on it to see the window. The strip at the far right\n"
    "  shows the desktop.\n"
    "* Drag a window to the top edge to fill the screen, or to a side to\n"
    "  fill half of it.\n"
    "* Windows programs run: ARM64 ones directly, x64 ones through\n"
    "  RibOS's x64 interpreter. See Start > All apps > Windows Samples\n"
    "  and Windows Samples (x64). Type WINVER, SYSTEMINFO or\n"
    "  DRIVERQUERY in the Command Prompt.\n"
    "* Double-click Computer to browse your files, or open Explorer from\n"
    "  Start > Programs. File names can be long and have spaces, and\n"
    "  folders hold your files. Deleted files wait in the Trash.\n"
    "* Right-click almost anything to see what you can do with it.\n"
    "  Right-click the desktop and choose Properties for wallpaper,\n"
    "  colours and screen savers.\n"
    "* Alt+Tab switches windows, Alt+F4 closes one, F2 renames a file.\n"
    "\n"
    "Try the Command Prompt: type HELP, PING 10.0.2.2 or IPCONFIG.\n"
    "\n"
    "Files are kept in memory. If your computer has a RibFS disk they\n"
    "are saved on it too: type FORMAT in the Command Prompt once.\n";

static const char roadmap[] =
    "RibOS roadmap\n"
    "=============\n"
    "\n"
    "1.0  Kernel for arm64 and x86, drivers, networking (DHCP, DNS,\n"
    "     ping), tiled windows and the first programs.\n"
    "3.1  Overlapping windows, Program Manager, File Manager, Control\n"
    "     Panel, colour schemes, Patience and Mines; a UEFI ISO for\n"
    "     arm64 machines and UTM on the Mac.\n"
    "95   Taskbar and Start menu, Explorer, long file names and folders,\n"
    "     the Trash, property sheets, wallpapers, screen savers and a\n"
    "     new look.\n"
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
    if (n == 0 || n > FS_NAME_MAX || name[0] == ' ' || name[n - 1] == ' ' || name[n - 1] == '.')
        return false;
    if (!strcmp(name, ".") || !strcmp(name, ".."))
        return false;
    for (size_t i = 0; i < n; i++)
        if ((unsigned char)name[i] < 32 || strchr("\\/:*?\"<>|", name[i]))
            return false;
    return true;
}

static bool valid_path(const char *path)
{
    if (!*path || strlen(path) >= FS_PATH_MAX)
        return false;
    char part[FS_PATH_MAX];
    for (const char *p = path;;) {
        const char *slash = strchr(p, '/');
        size_t n = slash ? (size_t)(slash - p) : strlen(p);
        memcpy(part, p, n);
        part[n] = 0;
        if (!fs_valid_name(part) && !(part[0] == '$' && n > 1))
            return false;
        if (!slash)
            return true;
        p = slash + 1;
    }
}

/* trims spaces and slashes, drops a "C:" in front and turns "\" into "/" */
void fs_normalize(const char *in, char *out)
{
    while (*in == ' ')
        in++;
    if ((in[0] == 'c' || in[0] == 'C') && in[1] == ':')
        in += 2;
    while (*in == ' ' || *in == '/' || *in == '\\')
        in++;
    int n = 0;
    for (; *in && n < FS_PATH_MAX - 1; in++) {
        char c = *in == '\\' ? '/' : *in;
        if (c == '/' && n && out[n - 1] == '/')
            continue;
        out[n++] = c;
    }
    while (n && (out[n - 1] == ' ' || out[n - 1] == '/'))
        n--;
    out[n] = 0;
}

/* "Documents/Letter.txt" as people see it: "C:\Documents\Letter.txt" */
void fs_display_path(const char *path, char *out, size_t n)
{
    ksnprintf(out, n, "C:\\%s", path);
    for (char *p = out; *p; p++)
        if (*p == '/')
            *p = '\\';
}

const char *fs_basename(const char *path)
{
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

void fs_dirname(const char *path, char *out)
{
    const char *slash = strrchr(path, '/');
    size_t n = slash ? (size_t)(slash - path) : 0;
    memcpy(out, path, n);
    out[n] = 0;
}

void fs_join(const char *dir, const char *name, char *out)
{
    if (*dir)
        ksnprintf(out, FS_PATH_MAX, "%s/%s", dir, name);
    else
        strlcpy(out, name, FS_PATH_MAX);
}

int fs_count(void) { return nfiles; }
file_t *fs_get(int i) { return (i >= 0 && i < nfiles) ? &files[i] : NULL; }

static file_t *find_entry(const char *n);

file_t *fs_find(const char *path)
{
    char n[FS_PATH_MAX];
    fs_normalize(path, n);
    if (!*n)
        return NULL;
    for (int i = 0; i < nfiles; i++)
        if (!strcasecmp(files[i].name, n)) {
            fs_load(&files[i]);
            return &files[i];
        }
    return NULL;
}

static file_t *find_entry(const char *n)           /* without loading */
{
    for (int i = 0; i < nfiles; i++)
        if (!strcasecmp(files[i].name, n))
            return &files[i];
    return NULL;
}

bool fs_is_dir(const char *path)
{
    char n[FS_PATH_MAX];
    fs_normalize(path, n);
    if (!*n)
        return true;                    /* the top folder */
    file_t *f = find_entry(n);
    return f && f->dir;
}

/* is path inside dir (at any depth)? */
static bool inside(const char *path, const char *dir)
{
    size_t n = strlen(dir);
    return n && !strncasecmp(path, dir, n) && path[n] == '/';
}

static uint32_t now(void)
{
    rtc_time_t t;
    rtc_read(&t);
    return (uint32_t)rtc_to_unix(&t);
}

static file_t *new_entry(const char *n)
{
    if (nfiles >= FS_MAX_ENTRIES)
        return NULL;
    file_t *f = &files[nfiles++];
    memset(f, 0, sizeof *f);
    strlcpy(f->name, n, sizeof f->name);
    f->mtime = now();
    f->loaded = true;
    return f;
}

static bool make_parents(const char *n)
{
    char dir[FS_PATH_MAX];
    fs_dirname(n, dir);
    if (!*dir)
        return true;
    file_t *d = fs_find(dir);
    if (d)
        return d->dir;
    if (!make_parents(dir))
        return false;
    d = new_entry(dir);
    if (d)
        d->dir = true;
    return d != NULL;
}

static file_t *put(const char *name, const void *data, uint32_t size)
{
    char n[FS_PATH_MAX];
    fs_normalize(name, n);
    if (!valid_path(n))
        return NULL;
    file_t *f = fs_find(n);
    if (f && f->dir)
        return NULL;
    if (!f) {
        if (!make_parents(n) || !(f = new_entry(n)))
            return NULL;
    }
    uint8_t *copy = kmalloc(size + 1);
    if (!copy)
        return NULL;
    memcpy(copy, data, size);
    copy[size] = 0;
    kfree(f->data);
    f->data = copy;
    f->size = size;
    f->mtime = now();
    f->loaded = true;
    f->dirty = true;
    return f;
}

static bool room_for(uint32_t size) { return fs_bytes_used() + size + 64 * 1024 <= fs_bytes_total(); }

file_t *fs_write(const char *name, const void *data, uint32_t size)
{
    if (!room_for(size))
        return NULL;
    file_t *f = put(name, data, size);
    if (f)
        fs_sync();
    return f;
}

file_t *fs_write_nosync(const char *name, const void *data, uint32_t size)
{
    if (!room_for(size))
        return NULL;
    return put(name, data, size);
}

file_t *fs_mkdir(const char *path)
{
    char n[FS_PATH_MAX];
    fs_normalize(path, n);
    if (!valid_path(n))
        return NULL;
    file_t *f = fs_find(n);
    if (f)
        return f->dir ? f : NULL;
    if (!make_parents(n) || !(f = new_entry(n)))
        return NULL;
    f->dir = true;
    fs_sync();
    return f;
}

static void remove_at(int i)
{
    kfree(files[i].data);
    memmove(&files[i], &files[i + 1], (nfiles - i - 1) * sizeof(file_t));
    nfiles--;
}

bool fs_delete(const char *path)
{
    file_t *f = fs_find(path);
    if (!f)
        return false;
    char n[FS_PATH_MAX];
    strlcpy(n, f->name, sizeof n);
    for (int i = nfiles - 1; i >= 0; i--)
        if (!strcasecmp(files[i].name, n) || inside(files[i].name, n))
            remove_at(i);
    fs_sync();
    return true;
}

/* rename or move; a folder takes everything in it along */
static bool move(const char *from, const char *to, bool sync)
{
    char src[FS_PATH_MAX], dst[FS_PATH_MAX];
    file_t *f = fs_find(from);
    fs_normalize(to, dst);
    if (!f || !valid_path(dst))
        return false;
    strlcpy(src, f->name, sizeof src);
    file_t *other = fs_find(dst);
    if (other && other != f)
        return false;
    if (f->dir && inside(dst, src))
        return false;                       /* a folder into itself */
    if (!make_parents(dst))
        return false;
    f = fs_find(src);                       /* make_parents may have moved the table */
    size_t sn = strlen(src);
    for (int i = 0; i < nfiles; i++) {
        if (inside(files[i].name, src)) {
            char moved[FS_PATH_MAX];
            ksnprintf(moved, sizeof moved, "%s%s", dst, files[i].name + sn);
            strlcpy(files[i].name, moved, sizeof files[i].name);
        }
    }
    strlcpy(f->name, dst, sizeof f->name);
    if (sync)
        fs_sync();
    return true;
}

bool fs_rename(const char *from, const char *to) { return move(from, to, true); }

bool fs_copy(const char *from, const char *to)
{
    file_t *f = fs_find(from);
    if (!f)
        return false;
    char src[FS_PATH_MAX], dst[FS_PATH_MAX];
    strlcpy(src, f->name, sizeof src);
    fs_normalize(to, dst);
    if (fs_find(dst) || inside(dst, src))
        return false;
    if (!f->dir)
        return fs_write(dst, f->data, f->size) != NULL;
    if (!fs_mkdir(dst))
        return false;
    size_t sn = strlen(src);
    for (int i = 0; i < nfiles; i++) {
        if (!inside(files[i].name, src))
            continue;
        char target[FS_PATH_MAX];
        ksnprintf(target, sizeof target, "%s%s", dst, files[i].name + sn);
        if (files[i].dir)
            fs_mkdir(target);
        else if (!fs_load(&files[i]) || !put(target, files[i].data, files[i].size))
            return false;
    }
    fs_sync();
    return true;
}

/* the entries directly in a folder: folders first, then by name */
int fs_list(const char *dir, file_t **out, int max, bool hidden)
{
    char d[FS_PATH_MAX];
    fs_normalize(dir, d);
    size_t dn = strlen(d);
    int n = 0;
    for (int i = 0; i < nfiles && n < max; i++) {
        const char *name = files[i].name;
        if (dn ? !inside(name, d) : false)
            continue;
        const char *rest = dn ? name + dn + 1 : name;
        if (strchr(rest, '/') || (!hidden && rest[0] == '$'))
            continue;
        out[n++] = &files[i];
    }
    for (int i = 1; i < n; i++) {           /* insertion sort */
        file_t *f = out[i];
        int j = i - 1;
        while (j >= 0 && (out[j]->dir < f->dir ||
                          (out[j]->dir == f->dir && strcasecmp(fs_basename(out[j]->name), fs_basename(f->name)) > 0))) {
            out[j + 1] = out[j];
            j--;
        }
        out[j + 1] = f;
    }
    return n;
}

uint32_t fs_size(const char *path)
{
    char n[FS_PATH_MAX];
    fs_normalize(path, n);
    file_t *f = find_entry(n);
    if (!f)
        return 0;
    if (!f->dir)
        return f->size;
    uint32_t total = 0;
    for (int i = 0; i < nfiles; i++)
        if (inside(files[i].name, f->name))
            total += files[i].size;
    return total;
}

/* ---- the Trash ---------------------------------------------------------------- */

static void trash_name(const char *path, char *out)
{
    char enc[FS_PATH_MAX];
    strlcpy(enc, path, sizeof enc);
    for (char *p = enc; *p; p++)
        if (*p == '/')
            *p = '\\';
    ksnprintf(out, FS_PATH_MAX, FS_TRASH "/%s", enc);
}

bool fs_trash(const char *path)
{
    file_t *f = fs_find(path);
    if (!f)
        return false;
    if (inside(f->name, FS_TRASH) || !strcasecmp(f->name, FS_TRASH))
        return fs_delete(path);             /* already in the Trash: gone for good */
    char t[FS_PATH_MAX];
    trash_name(f->name, t);
    if (strlen(t) >= FS_PATH_MAX - 1)
        return fs_delete(path);
    if (fs_find(t))
        fs_delete(t);
    if (!fs_find(FS_TRASH) && !fs_mkdir(FS_TRASH))
        return false;
    return fs_rename(f->name, t);
}

/* where a trashed item came from */
void fs_trash_origin(const char *trashed, char *out)
{
    const char *name = fs_basename(trashed);
    strlcpy(out, name, FS_PATH_MAX);
    for (char *p = out; *p; p++)
        if (*p == '\\')
            *p = '/';
}

bool fs_restore(const char *trashed)
{
    char orig[FS_PATH_MAX];
    fs_trash_origin(trashed, orig);
    if (fs_find(orig))
        return false;
    return fs_rename(trashed, orig);
}

int fs_trash_count(void)
{
    file_t *list[FS_MAX_FILES];
    return fs_list(FS_TRASH, list, FS_MAX_FILES, true);
}

void fs_empty_trash(void)
{
    if (fs_find(FS_TRASH))
        fs_delete(FS_TRASH);
}

uint64_t fs_bytes_used(void)
{
    uint64_t total = 0;
    for (int i = 0; i < nfiles; i++)
        total += (files[i].size + 511) / 512 * 512;
    return total;
}

uint64_t fs_bytes_total(void)
{
    if (mounted && disk && disk->sectors > DATA_START)
        return (uint64_t)(disk->sectors - DATA_START) * 512;
    return RAM_TOTAL;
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

bool fs_load(file_t *f)
{
    if (!f || f->loaded || f->dir)
        return true;
    uint32_t sectors = (f->size + 511) / 512;
    uint8_t *buf = kmalloc(sectors * 512 + 1);
    if (!buf)
        return false;
    if (!mounted || !f->lba || !disk_io(false, f->lba, buf, sectors)) {
        kprintf("fs: cannot read %s\n", f->name);
        kfree(buf);
        return false;
    }
    buf[f->size] = 0;
    f->data = buf;
    f->loaded = true;
    return true;
}

static void load_all(void)
{
    for (int i = 0; i < nfiles; i++)
        fs_load(&files[i]);
}

/* every file's contents get written out again (a new or converted volume) */
static void mark_all_dirty(void)
{
    for (int i = 0; i < nfiles; i++) {
        files[i].dirty = !files[i].dir;
        files[i].lba = 0;
    }
}

/* a run of free sectors: after the last file if it fits, else the first gap */
static uint32_t allocate(uint32_t sectors)
{
    uint32_t end = DATA_START;
    for (int i = 0; i < nfiles; i++)
        if (files[i].lba && files[i].size)
            end = MAX(end, files[i].lba + (files[i].size + 511) / 512);
    if ((uint64_t)end + sectors <= disk->sectors)
        return end;
    uint32_t at = DATA_START;
    for (;;) {                              /* first fit: move past whatever overlaps */
        bool moved = false;
        for (int i = 0; i < nfiles; i++) {
            uint32_t s = files[i].lba, n = (files[i].size + 511) / 512;
            if (s && n && s < at + sectors && at < s + n) {
                at = s + n;
                moved = true;
            }
        }
        if (!moved)
            return (uint64_t)at + sectors <= disk->sectors ? at : 0;
    }
}

static bool write_volume(void)
{
    /* the contents of changed files, each to a new place */
    for (int i = 0; i < nfiles; i++) {
        file_t *f = &files[i];
        if (!f->dirty)
            continue;
        if (f->dir || !f->size) {
            f->lba = 0;
            f->dirty = false;
            continue;
        }
        uint32_t sectors = (f->size + 511) / 512;
        f->lba = 0;
        uint32_t at = allocate(sectors);
        if (!at)
            return false;
        uint8_t *buf = kmalloc(sectors * 512);
        if (!buf)
            return false;
        memcpy(buf, f->data, f->size);
        memset(buf + f->size, 0, sectors * 512 - f->size);
        bool ok = disk_io(true, at, buf, sectors);
        kfree(buf);
        if (!ok)
            return false;
        f->lba = at;
        f->dirty = false;
    }
    /* the table, to the copy not in use */
    uint8_t *table = kzalloc(TABLE_SECTORS * 512);
    if (!table)
        return false;
    uint8_t *p = table, *end = table + TABLE_SECTORS * 512;
    for (int i = 0; i < nfiles; i++) {
        file_t *f = &files[i];
        uint16_t len = strlen(f->name);
        if (p + 16 + len > end) {
            kfree(table);
            return false;
        }
        memcpy(p, &len, 2);
        p[2] = f->dir ? 1 : 0;
        p[3] = 0;
        memcpy(p + 4, &f->size, 4);
        memcpy(p + 8, &f->mtime, 4);
        memcpy(p + 12, &f->lba, 4);
        memcpy(p + 16, f->name, len);
        p += 16 + len;
    }
    uint32_t bytes = p - table, sectors = (bytes + 511) / 512, next = slot ^ 1;
    uint8_t sector[512];
    memset(sector, 0, sizeof sector);
    super_t *s = (super_t *)sector;
    memcpy(s->magic, "RIBFS3\0\0", 8);
    s->version = 3;
    s->count = nfiles;
    s->bytes = bytes;
    s->checksum = checksum(table, bytes);
    s->slot = next;
    s->generation = generation + 1;
    bool ok = disk_io(true, 1 + next * TABLE_SECTORS, table, MAX(sectors, 1u)) && disk_io(true, 0, sector, 1);
    kfree(table);
    if (ok) {
        slot = next;
        generation++;
    }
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

static void clear_files(void)
{
    for (int i = 0; i < nfiles; i++)
        kfree(files[i].data);
    nfiles = 0;
}

static void mount(void)
{
    uint8_t sector[512];
    if (!disk_io(false, 0, sector, 1)) {
        strlcpy(status, "Disk read error", sizeof status);
        return;
    }
    super_t *s = (super_t *)sector;
    int version = !memcmp(s->magic, "RIBFS1", 6) ? 1 : !memcmp(s->magic, "RIBFS2", 6) ? 2 :
                  !memcmp(s->magic, "RIBFS3", 6) ? 3 : 0;
    if (!version) {
        ksnprintf(status, sizeof status, "%s: not a RibFS disk", disk->name);
        return;
    }
    if (disk->sectors <= DATA_START + 64) {
        ksnprintf(status, sizeof status, "%s is too small for RibFS", disk->name);
        return;
    }
    mounted = true;
    if (s->count == 0) {            /* freshly formatted: store the default files */
        slot = 1;
        generation = 0;
        mark_all_dirty();
        fs_sync();
        ksnprintf(status, sizeof status, "RibFS on %s (new)", disk->name);
        return;
    }
    if (version == 3) {
        if (s->bytes > TABLE_SECTORS * 512 || s->count > FS_MAX_ENTRIES || s->slot > 1) {
            strlcpy(status, "RibFS volume damaged", sizeof status);
            mounted = false;
            return;
        }
        uint8_t *table = kmalloc(TABLE_SECTORS * 512);
        uint32_t sectors = (s->bytes + 511) / 512;
        if (!table || !disk_io(false, 1 + s->slot * TABLE_SECTORS, table, MAX(sectors, 1u)) ||
            checksum(table, s->bytes) != s->checksum) {
            strlcpy(status, "RibFS volume damaged", sizeof status);
            mounted = false;
            kfree(table);
            return;
        }
        clear_files();
        slot = s->slot;
        generation = s->generation;
        uint8_t *p = table, *end = table + s->bytes;
        for (uint32_t i = 0; i < s->count && p + 16 <= end; i++) {
            uint16_t len;
            uint32_t size, mtime, lba;
            memcpy(&len, p, 2);
            memcpy(&size, p + 4, 4);
            memcpy(&mtime, p + 8, 4);
            memcpy(&lba, p + 12, 4);
            if (len >= FS_PATH_MAX || p + 16 + len > end || nfiles >= FS_MAX_ENTRIES)
                break;
            file_t *f = &files[nfiles++];
            memset(f, 0, sizeof *f);
            memcpy(f->name, p + 16, len);
            f->name[len] = 0;
            f->dir = p[2] & 1;
            f->size = size;
            f->mtime = mtime;
            f->lba = lba;
            f->loaded = f->dir || !size;
            p += 16 + len;
        }
        kfree(table);
        ksnprintf(status, sizeof status, "RibFS on %s, %d files", disk->name, nfiles);
        return;
    }
    if (s->bytes > OLD_MAX_BYTES || s->count > FS_MAX_ENTRIES) {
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
    /* the disk's files replace the built-in ones (fs_init puts back the
     * current read-me files afterwards) */
    clear_files();
    uint8_t *p = buf, *end = buf + s->bytes;
    for (uint32_t i = 0; i < s->count; i++) {
        char name[FS_PATH_MAX];
        uint32_t size, mtime = 0;
        bool dir = false;
        if (version == 1) {
            if (p + 36 > end)
                break;
            memcpy(name, p, 32);
            name[31] = 0;
            memcpy(&size, p + 32, 4);
            p += 36;
        } else {
            if (p + 12 > end)
                break;
            uint16_t len;
            memcpy(&len, p, 2);
            dir = p[2] & 1;
            memcpy(&size, p + 4, 4);
            memcpy(&mtime, p + 8, 4);
            if (len >= FS_PATH_MAX || p + 12 + len > end)
                break;
            memcpy(name, p + 12, len);
            name[len] = 0;
            p += 12 + len;
        }
        if (p + size > end)
            break;
        file_t *f = dir ? (fs_find(name) ? NULL : new_entry(name)) : put(name, p, size);
        if (f) {
            f->dir = dir;
            if (mtime)
                f->mtime = mtime;
        }
        p += size;
    }
    kfree(buf);
    /* convert to RibFS 3: the old volume's area becomes the tables */
    slot = 1;
    generation = 0;
    mark_all_dirty();
    fs_sync();
    ksnprintf(status, sizeof status, "RibFS on %s, %d files (converted to RibFS 3)", disk->name, nfiles);
}

/* A disk we may format: writable, and not a CD image (ISO 9660 "CD001"). */
static bool formattable(blockdev_t *b)
{
    if (b->readonly || b->sectors < 128)
        return false;
    uint8_t sector[512];
    if (!b->read(b, 1, 1, sector) || !memcmp(sector, "EFI PART", 8))
        return false;                           /* partitioned: Setup's business */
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
    if (!disk || disk->sectors <= DATA_START + 64)
        return false;
    load_all();
    mark_all_dirty();
    slot = 1;
    generation = 0;
    mounted = true;
    bool ok = fs_sync();
    if (ok)
        ksnprintf(status, sizeof status, "RibFS on %s (formatted)", disk->name);
    return ok;
}

/* Setup is about to repartition this disk: stop saving to it */
void fs_release(blockdev_t *b)
{
    if (mounted && (disk == b || block_parent(disk) == b)) {
        load_all();                     /* nothing can be read from it after this */
        mounted = false;
    }
}

/* Setup: keep everything on this (new) partition from now on */
bool fs_use_disk(blockdev_t *b)
{
    load_all();                         /* everything comes along to the new partition */
    mark_all_dirty();
    slot = 1;
    generation = 0;
    disk = b;
    mounted = true;
    bool ok = fs_sync();
    if (ok)
        ksnprintf(status, sizeof status, "RibFS on %s", disk->name);
    return ok;
}

bool fs_disk_mounted(void) { return mounted; }
const char *fs_disk_name(void) { return disk ? disk->name : "none"; }
const char *fs_disk_status(void) { return status; }

static void defaults(void)
{
    put("README.TXT", readme, sizeof readme - 1);
    put("ROADMAP.TXT", roadmap, sizeof roadmap - 1);
    if (!fs_find("Documents"))
        new_entry("Documents")->dir = true;
    if (!fs_find("Desktop"))
        new_entry("Desktop")->dir = true;
}

void fs_init(void)
{
    defaults();
    /* use the first disk that holds RibFS; otherwise remember the first
     * disk only to report on it */
    for (int i = 0; i < block_count() && !mounted; i++) {
        disk = block_get(i);
        mount();
    }
    if (mounted) {
        bool had_docs = fs_find("Documents") != NULL;
        defaults();                     /* newer read-me files, standard folders */
        if (!had_docs)
            fs_sync();
    }
    if (!mounted) {
        disk = block_count() ? block_get(0) : NULL;
        if (disk)
            strlcpy(status, "Files are in memory only (no RibFS disk: use Format disk)", sizeof status);
    }
    kprintf("fs: %s\n", status);
}
