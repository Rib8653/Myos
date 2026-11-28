/* RibOS - installing RibOS on a hard disk (used by Setup, gui/setup.c).
 *
 * The disk gets a GPT partition table with two partitions:
 *   1. an EFI system partition (64 MiB) holding a copy of the CD's boot image
 *      (EFIBOOT.IMG: a small FAT disk with \EFI\BOOT\BOOTAA64.EFI), so UEFI
 *      firmware starts RibOS from the disk;
 *   2. a RibOS data partition (the rest) where the file system keeps
 *      everything: files, settings and user accounts.
 * The boot image is read from the CD through its ISO 9660 file system. */
#include "install.h"
#include "fs.h"

#define ESP_START   2048u
#define ESP_SECTORS (64u * 2048)            /* 64 MiB */
#define CHUNK       128u                    /* sectors copied per step */

/* GUIDs as stored on disk (the first three fields little-endian) */
static const uint8_t esp_type[16] = { 0x28, 0x73, 0x2A, 0xC1, 0x1F, 0xF8, 0xD2, 0x11,
                                      0xBA, 0x4B, 0x00, 0xA0, 0xC9, 0x3E, 0xC9, 0x3B };
static const uint8_t ribos_type[16] = { 0x4F, 0x42, 0x49, 0x52, 0x58, 0x50, 0x52, 0x46,     /* "RIBO" ... */
                                        0x8A, 0x31, 0x52, 0x69, 0x62, 0x4F, 0x53, 0x21 };

/* ---- ISO 9660: finding a file in the CD's top folder ---------------------------- */

static uint8_t sector_buf[2048 * 4];

static bool iso_find(blockdev_t *cd, const char *want, uint32_t *lba512, uint32_t *size)
{
    if (!cd->read(cd, 16 * 4, 4, sector_buf) || memcmp(sector_buf + 1, "CD001", 5) || sector_buf[0] != 1)
        return false;
    uint32_t root, root_size;
    memcpy(&root, sector_buf + 156 + 2, 4);
    memcpy(&root_size, sector_buf + 156 + 10, 4);
    root_size = MIN(root_size, 64u * 1024);
    uint8_t *dir = kmalloc(root_size + 2048);
    if (!dir)
        return false;
    bool found = false;
    if (cd->read(cd, root * 4, (root_size + 511) / 512, dir)) {
        for (uint32_t pos = 0; pos < root_size;) {
            uint8_t len = dir[pos];
            if (len == 0) {                         /* records never cross a sector */
                pos = (pos / 2048 + 1) * 2048;
                continue;
            }
            uint8_t nlen = dir[pos + 32];
            char name[64];
            int n = 0;
            for (int i = 0; i < nlen && n < 63 && dir[pos + 33 + i] != ';'; i++)
                name[n++] = dir[pos + 33 + i];
            name[n] = 0;
            if (!strcasecmp(name, want)) {
                memcpy(lba512, dir + pos + 2, 4);
                *lba512 *= 4;
                memcpy(size, dir + pos + 10, 4);
                found = true;
                break;
            }
            pos += len;
        }
    }
    kfree(dir);
    return found;
}

bool install_find_source(install_t *st)
{
    for (int i = 0; i < block_count(); i++) {
        blockdev_t *b = block_get(i);
        if (b->readonly && iso_find(b, "EFIBOOT.IMG", &st->img_lba, &st->img_size) && st->img_size) {
            st->src = b;
            return true;
        }
    }
    return false;
}

int install_targets(blockdev_t **out, int max)
{
    int n = 0;
    for (int i = 0; i < block_count() && n < max; i++) {
        blockdev_t *b = block_get(i);
        if (b->readonly || block_parent(b) || b->sectors < INSTALL_MIN_SECTORS)
            continue;
        out[n++] = b;
    }
    return n;
}

bool install_has_ribos(blockdev_t *disk)
{
    for (int i = 0; i < block_count(); i++) {
        blockdev_t *p = block_get(i);
        uint8_t s[512];
        if (block_parent(p) == disk && p->read(p, 0, 1, s) && !memcmp(s, "RIBFS", 5))
            return true;
    }
    return false;
}

/* ---- GPT ------------------------------------------------------------------------- */

static uint32_t crc32(const uint8_t *p, size_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) {
        c ^= p[i];
        for (int k = 0; k < 8; k++)
            c = (c >> 1) ^ (0xEDB88320u & -(c & 1));
    }
    return ~c;
}

static void random_guid(uint8_t *g)
{
    for (int i = 0; i < 16; i += 4) {
        uint32_t r = rand32();
        memcpy(g + i, &r, 4);
    }
    g[7] = (g[7] & 0x0F) | 0x40;                /* version 4 */
    g[8] = (g[8] & 0x3F) | 0x80;
}

static void put_name(uint8_t *e, const char *name)
{
    for (int i = 0; name[i] && i < 36; i++)
        e[56 + 2 * i] = name[i];
}

static void header(uint8_t *h, uint64_t this_lba, uint64_t other_lba, uint64_t entries_lba, uint64_t last_usable,
                   const uint8_t *disk_guid, uint32_t entries_crc)
{
    memset(h, 0, 512);
    memcpy(h, "EFI PART", 8);
    uint32_t rev = 0x00010000, size = 92, n = 128, esize = 128;
    uint64_t first_usable = 34;
    memcpy(h + 8, &rev, 4);
    memcpy(h + 12, &size, 4);
    memcpy(h + 24, &this_lba, 8);
    memcpy(h + 32, &other_lba, 8);
    memcpy(h + 40, &first_usable, 8);
    memcpy(h + 48, &last_usable, 8);
    memcpy(h + 56, disk_guid, 16);
    memcpy(h + 72, &entries_lba, 8);
    memcpy(h + 80, &n, 4);
    memcpy(h + 84, &esize, 4);
    memcpy(h + 88, &entries_crc, 4);
    uint32_t crc = crc32(h, 92);
    memcpy(h + 16, &crc, 4);
}

static bool write_gpt(install_t *st)
{
    blockdev_t *d = st->disk;
    uint64_t last = d->sectors - 1, last_usable = d->sectors - 34;
    uint64_t data_start = ESP_START + ESP_SECTORS, data_end = (last_usable / 2048) * 2048 - 1;
    st->data_start = (uint32_t)data_start;
    uint8_t *e = kzalloc(128 * 128);
    uint8_t *s = kzalloc(512);
    if (!e || !s)
        goto fail;
    uint8_t disk_guid[16];
    random_guid(disk_guid);
    /* the two partitions */
    memcpy(e, esp_type, 16);
    random_guid(e + 16);
    uint64_t a = ESP_START, b = ESP_START + ESP_SECTORS - 1;
    memcpy(e + 32, &a, 8);
    memcpy(e + 40, &b, 8);
    put_name(e, "EFI system partition");
    memcpy(e + 128, ribos_type, 16);
    random_guid(e + 128 + 16);
    memcpy(e + 128 + 32, &data_start, 8);
    memcpy(e + 128 + 40, &data_end, 8);
    put_name(e + 128, "RibOS");
    uint32_t ecrc = crc32(e, 128 * 128);
    /* a protective MBR, so older tools see the disk as in use */
    s[446 + 4] = 0xEE;
    uint32_t one = 1, span = d->sectors - 1 > 0xFFFFFFFFu ? 0xFFFFFFFFu : d->sectors - 1;
    memcpy(s + 446 + 8, &one, 4);
    memcpy(s + 446 + 12, &span, 4);
    s[510] = 0x55;
    s[511] = 0xAA;
    if (!d->write(d, 0, 1, s))
        goto fail;
    header(s, 1, last, 2, last_usable, disk_guid, ecrc);
    if (!d->write(d, 1, 1, s) || !d->write(d, 2, 32, e))
        goto fail;
    header(s, last, 1, last - 32, last_usable, disk_guid, ecrc);
    if (!d->write(d, last - 32, 32, e) || !d->write(d, last, 1, s))
        goto fail;
    /* no stale file system at the start of the data partition */
    memset(s, 0, 512);
    d->write(d, (uint32_t)data_start, 1, s);
    kfree(e);
    kfree(s);
    return true;
fail:
    kfree(e);
    kfree(s);
    strlcpy(st->error, "Setup could not write to the disk.", sizeof st->error);
    return false;
}

/* ---- doing it, a step at a time ---------------------------------------------------- */

int install_step(install_t *st)
{
    uint32_t img_sectors = (st->img_size + 511) / 512;
    switch (st->stage) {
    case 0:                                     /* partitions */
        if (!st->src || !st->disk || img_sectors > ESP_SECTORS) {
            strlcpy(st->error, "Setup is missing the RibOS CD or a disk.", sizeof st->error);
            return -1;
        }
        fs_release(st->disk);
        if (!write_gpt(st))
            return -1;
        st->buf = kmalloc(CHUNK * 512);
        if (!st->buf) {
            strlcpy(st->error, "There is not enough memory.", sizeof st->error);
            return -1;
        }
        st->copied = 0;
        st->stage = 1;
        return 10;
    case 1: {                                   /* the boot partition */
        uint32_t n = MIN(CHUNK, img_sectors - st->copied);
        if (!st->src->read(st->src, st->img_lba + st->copied, n, st->buf) ||
            !st->disk->write(st->disk, ESP_START + st->copied, n, st->buf)) {
            strlcpy(st->error, "Setup could not copy the files RibOS starts from.", sizeof st->error);
            return -1;
        }
        st->copied += n;
        if (st->copied >= img_sectors) {
            kfree(st->buf);
            st->buf = NULL;
            st->stage = 2;
        }
        return 10 + (int)(70ULL * st->copied / img_sectors);
    }
    case 2: {                                   /* the data partition: everything else */
        block_scan_partitions();
        blockdev_t *part = NULL;
        for (int i = 0; i < block_count() && !part; i++) {
            blockdev_t *p = block_get(i);
            if (block_parent(p) == st->disk && p->sectors > 0 && p->name[0] && strstr(p->name, "partition 2"))
                part = p;
        }
        if (!part || !fs_use_disk(part)) {
            strlcpy(st->error, "Setup could not prepare the RibOS partition.", sizeof st->error);
            return -1;
        }
        st->stage = 3;
        return 95;
    }
    default:
        return 100;
    }
}
