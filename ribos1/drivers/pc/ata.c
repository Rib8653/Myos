/* RibOS 1.0 - ATA/IDE disk driver (28-bit LBA, PIO). */
#include "pc.h"

typedef struct ata_drive {
    bool     present;
    uint16_t io, ctrl;
    bool     slave;
    uint32_t sectors;
    char     model[41];
    blockdev_t blk;
} ata_drive_t;

static ata_drive_t drives[4];
static bool blk_read(blockdev_t *b, uint32_t lba, uint32_t count, void *buf);
static bool blk_write(blockdev_t *b, uint32_t lba, uint32_t count, const void *buf);

#define REG_DATA     0
#define REG_ERROR    1
#define REG_COUNT    2
#define REG_LBA0     3
#define REG_LBA1     4
#define REG_LBA2     5
#define REG_DRIVE    6
#define REG_STATUS   7
#define REG_COMMAND  7

#define ST_ERR  0x01
#define ST_DRQ  0x08
#define ST_DF   0x20
#define ST_BSY  0x80

static bool wait_ready(ata_drive_t *d, bool need_drq)
{
    for (int i = 0; i < 1000000; i++) {
        uint8_t s = inb(d->io + REG_STATUS);
        if (s == 0xFF)
            return false;
        if (s & ST_BSY)
            continue;
        if (s & (ST_ERR | ST_DF))
            return false;
        if (!need_drq || (s & ST_DRQ))
            return true;
    }
    return false;
}

static void delay400(ata_drive_t *d)
{
    for (int i = 0; i < 4; i++)
        inb(d->ctrl);
}

static void identify(ata_drive_t *d)
{
    outb(d->io + REG_DRIVE, d->slave ? 0xB0 : 0xA0);
    delay400(d);
    outb(d->io + REG_COUNT, 0);
    outb(d->io + REG_LBA0, 0);
    outb(d->io + REG_LBA1, 0);
    outb(d->io + REG_LBA2, 0);
    outb(d->io + REG_COMMAND, 0xEC);           /* IDENTIFY DEVICE */
    uint8_t s = inb(d->io + REG_STATUS);
    if (s == 0 || s == 0xFF)
        return;
    for (int i = 0; i < 1000000 && (inb(d->io + REG_STATUS) & ST_BSY); i++)
        ;
    if (inb(d->io + REG_LBA1) || inb(d->io + REG_LBA2))
        return;                                 /* ATAPI or SATA: not a PATA disk */
    if (!wait_ready(d, true))
        return;
    uint16_t id[256];
    for (int i = 0; i < 256; i++)
        id[i] = inw(d->io + REG_DATA);
    d->sectors = id[60] | ((uint32_t)id[61] << 16);
    for (int i = 0; i < 20; i++) {
        d->model[i * 2] = id[27 + i] >> 8;
        d->model[i * 2 + 1] = id[27 + i] & 0xFF;
    }
    d->model[40] = 0;
    for (int i = 39; i >= 0 && d->model[i] == ' '; i--)
        d->model[i] = 0;
    d->present = d->sectors > 0;
}

void ata_init(void)
{
    static const uint16_t io[2] = { 0x1F0, 0x170 }, ctrl[2] = { 0x3F6, 0x376 };
    for (int i = 0; i < 4; i++) {
        ata_drive_t *d = &drives[i];
        memset(d, 0, sizeof *d);
        d->io = io[i / 2];
        d->ctrl = ctrl[i / 2];
        d->slave = i & 1;
        if (inb(d->io + REG_STATUS) == 0xFF)
            continue;                           /* floating bus: no controller */
        outb(d->ctrl, 0x02);                    /* nIEN: we poll */
        identify(d);
        if (d->present) {
            ksnprintf(d->blk.name, sizeof d->blk.name, "%s (IDE %s %s)", d->model,
                      i < 2 ? "primary" : "secondary", d->slave ? "slave" : "master");
            d->blk.sectors = d->sectors;
            d->blk.read = blk_read;
            d->blk.write = blk_write;
            d->blk.priv = d;
            block_register(&d->blk);
        }
    }
}


static bool setup(ata_drive_t *d, uint32_t lba, uint8_t count, uint8_t cmd)
{
    if (!d || !d->present || lba + count > d->sectors)
        return false;
    if (!wait_ready(d, false))
        return false;
    outb(d->io + REG_DRIVE, 0xE0 | (d->slave ? 0x10 : 0) | ((lba >> 24) & 0x0F));
    delay400(d);
    outb(d->io + REG_COUNT, count);
    outb(d->io + REG_LBA0, lba & 0xFF);
    outb(d->io + REG_LBA1, (lba >> 8) & 0xFF);
    outb(d->io + REG_LBA2, (lba >> 16) & 0xFF);
    outb(d->io + REG_COMMAND, cmd);
    return true;
}

static bool ata_read(ata_drive_t *d, uint32_t lba, uint8_t count, void *buf)
{
    if (!setup(d, lba, count, 0x20))           /* READ SECTORS */
        return false;
    uint16_t *p = buf;
    for (int s = 0; s < (count ? count : 256); s++) {
        delay400(d);
        if (!wait_ready(d, true))
            return false;
        for (int i = 0; i < 256; i++)
            *p++ = inw(d->io + REG_DATA);
    }
    return true;
}

static bool ata_write(ata_drive_t *d, uint32_t lba, uint8_t count, const void *buf)
{
    if (!setup(d, lba, count, 0x30))           /* WRITE SECTORS */
        return false;
    const uint16_t *p = buf;
    for (int s = 0; s < (count ? count : 256); s++) {
        delay400(d);
        if (!wait_ready(d, true))
            return false;
        for (int i = 0; i < 256; i++)
            outw(d->io + REG_DATA, *p++);
    }
    outb(d->io + REG_COMMAND, 0xE7);           /* CACHE FLUSH */
    return wait_ready(d, false);
}

static bool blk_read(blockdev_t *b, uint32_t lba, uint32_t count, void *buf)
{
    uint8_t *p = buf;
    while (count) {
        uint8_t n = count > 128 ? 128 : count;
        if (!ata_read(b->priv, lba, n, p))
            return false;
        lba += n;
        p += n * 512;
        count -= n;
    }
    return true;
}

static bool blk_write(blockdev_t *b, uint32_t lba, uint32_t count, const void *buf)
{
    const uint8_t *p = buf;
    while (count) {
        uint8_t n = count > 128 ? 128 : count;
        if (!ata_write(b->priv, lba, n, p))
            return false;
        lba += n;
        p += n * 512;
        count -= n;
    }
    return true;
}
