/* RibOS 1.0 - registry of block devices (disks). */
#include "drivers.h"

#define MAX_BLOCK 8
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
