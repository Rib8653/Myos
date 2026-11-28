/* RibOS - registry of block devices (disks). */
#include "drivers.h"

#define MAX_BLOCK 16
static blockdev_t *devs[MAX_BLOCK];
static int ndevs;

void block_register(blockdev_t *b)
{
    if (ndevs < MAX_BLOCK) {
        devs[ndevs++] = b;
        kprintf("disk: %s, %u MiB\n", b->name, (unsigned)(b->sectors / 2048));
    }
}

int block_count(void) { return ndevs; }
blockdev_t *block_get(int i) { return (i >= 0 && i < ndevs) ? devs[i] : NULL; }

/* ---- partitions --------------------------------------------------------------------
 * The partitions of a GPT disk become block devices of their own, so the file
 * system finds its partition on an installed disk. */

typedef struct { blockdev_t dev; blockdev_t *disk; uint32_t start; } part_t;

static bool part_read(blockdev_t *b, uint32_t lba, uint32_t count, void *buf)
{
    part_t *p = b->priv;
    if (lba + count > b->sectors)
        return false;
    return p->disk->read(p->disk, p->start + lba, count, buf);
}

static bool part_write(blockdev_t *b, uint32_t lba, uint32_t count, const void *buf)
{
    part_t *p = b->priv;
    if (lba + count > b->sectors)
        return false;
    return p->disk->write(p->disk, p->start + lba, count, buf);
}

static bool is_partition(blockdev_t *b) { return b->read == part_read; }

void block_scan_partitions(void)
{
    int n = ndevs;
    for (int d = 0; d < n; d++) {
        blockdev_t *disk = devs[d];
        if (is_partition(disk) || disk->sectors < 64)
            continue;
        bool known = false;                     /* scanned before? */
        for (int k = 0; k < ndevs && !known; k++)
            known = is_partition(devs[k]) && ((part_t *)devs[k]->priv)->disk == disk;
        if (known)
            continue;
        static uint8_t buf[512 * 4];
        if (!disk->read(disk, 1, 1, buf) || memcmp(buf, "EFI PART", 8))
            continue;
        uint64_t entries_lba;
        uint32_t nentries, entry_size;
        memcpy(&entries_lba, buf + 72, 8);
        memcpy(&nentries, buf + 80, 4);
        memcpy(&entry_size, buf + 84, 4);
        if (entry_size < 128 || entry_size > 512 || nentries > 128)
            continue;
        for (uint32_t i = 0; i < nentries; i++) {
            uint32_t byte = i * entry_size, lba = entries_lba + byte / 512;
            if (!disk->read(disk, lba, 2, buf))
                break;
            const uint8_t *e = buf + byte % 512;
            static const uint8_t zero[16];
            if (!memcmp(e, zero, 16))
                continue;
            uint64_t first, last;
            memcpy(&first, e + 32, 8);
            memcpy(&last, e + 40, 8);
            if (first >= disk->sectors || last >= disk->sectors || last < first)
                continue;
            part_t *p = kzalloc(sizeof *p);
            if (!p)
                return;
            p->disk = disk;
            p->start = (uint32_t)first;
            ksnprintf(p->dev.name, sizeof p->dev.name, "%s, partition %u", disk->name, (unsigned)i + 1);
            p->dev.sectors = (uint32_t)(last - first + 1);
            p->dev.readonly = disk->readonly;
            p->dev.read = part_read;
            p->dev.write = part_write;
            p->dev.priv = p;
            block_register(&p->dev);
        }
    }
}

blockdev_t *block_parent(blockdev_t *b) { return is_partition(b) ? ((part_t *)b->priv)->disk : NULL; }
